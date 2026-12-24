#include "NavigationUiController.h"
#include "VimOptions.h"
#include "LinkHints.h"
#include "AppNavigationService.h"
#include "backend/Account.h"
#include "backend/PostProps.h"
#include "backend/FollowingModel.h"
#include "mainwindow.h"
#include "channel-tree/ChannelQuickList.h"
#include "channel-tree/ChannelTree.h"
#include "channel-tree/SidebarItem.h"
#include "chat-area/ChatArea.h"
#include "chat-area/ChatLogWidget.h"
#include "chat-area/outgoing-post/OutgoingPostCreator.h"
#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTimer>

namespace Mattermost {
namespace {
class ZoneFrame final : public QWidget {
public:
    static QWidget* outlineParent(QWidget* target)
    {
        if (qobject_cast<ChatLogWidget*>(target)) {
            for (auto* parent = target->parentWidget(); parent; parent = parent->parentWidget())
                if (qobject_cast<ChatArea*>(parent)) return parent;
        }
        return target;
    }
    explicit ZoneFrame(QWidget* target) : QWidget(outlineParent(target)), zone(target)
    {
        setObjectName(QStringLiteral("vimZone"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        updateBounds();
        show();
    }
    // Keyboard focus stays on the log. Its sibling header shares the outline.
    QPointer<QWidget> zone;
    void updateBounds()
    {
        if (!zone) return;
        auto bounds = parentWidget()->rect();
        if (zone != parentWidget())
            bounds.setBottom(zone->mapTo(parentWidget(), zone->rect().bottomLeft()).y());
        setGeometry(bounds);
    }
    bool typing = false;
    bool pending = false;
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setPen(QPen(palette().highlight(), 2, typing ? Qt::DashLine : Qt::SolidLine));
        p.drawRect(rect().adjusted(1, 1, -1, -1));
        if (pending || typing) {
            const int top = zone && zone != parentWidget() ? zone->mapTo(parentWidget(), QPoint()).y() : 0;
            QRect badge(width()-54, top+2, 52, fontMetrics().height()+2);
            p.fillRect(badge, palette().highlight());
            p.setPen(palette().highlightedText().color());
            p.drawText(badge, Qt::AlignCenter, pending ? QStringLiteral("g") : QStringLiteral("INSERT"));
        }
    }
};

struct Row {
    QPersistentModelIndex index;
    QPoint point;
    QString account, channel, thread;
};
Row snapshot(SidebarTreeView* view, const QModelIndex& index)
{
    using namespace SidebarItem;
    return {index, view->visualRect(index).intersected(view->viewport()->rect()).center(),
        index.data(AccountIdRole).toString(),
        index.data(qobject_cast<ChannelTree*>(view) ? IdRole : ChannelIdRole).toString(),
        index.data(ThreadIdRole).toString()};
}

class SidebarHints final : public QWidget {
public:
    SidebarHints(SidebarTreeView* tree, bool reverse)
        : QWidget(tree->viewport()), view(tree), inverted(reverse)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setObjectName(QStringLiteral("vimSidebarHints"));
        connect(tree->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { rebuild(); });
        const auto refresh = [this] { rebuild(); };
        connect(tree->model(), &QAbstractItemModel::modelReset, this, refresh);
        connect(tree->model(), &QAbstractItemModel::rowsInserted, this, refresh, Qt::QueuedConnection);
        connect(tree->model(), &QAbstractItemModel::rowsRemoved, this, refresh, Qt::QueuedConnection);
        connect(tree->model(), &QAbstractItemModel::layoutChanged, this, refresh, Qt::QueuedConnection);
        connect(tree, &QTreeView::expanded, this, refresh);
        connect(tree, &QTreeView::collapsed, this, refresh);
        rebuild();
        show();
    }
    void rebuild()
    {
        setGeometry(parentWidget()->rect());
        rows.clear();
        for (int y = 0; y < height();) {
            const auto index = view->indexAt({width()/2, y});
            if (!index.isValid()) { ++y; continue; }
            y = qMax(y+1, view->visualRect(index).bottom()+1);
            const int kind = index.data(SidebarItem::KindRole).toInt();
            if (kind == SidebarItem::Channel || kind == SidebarItem::Thread)
                rows.append(snapshot(view, index));
        }
        hints = LinkHints(int(rows.size()));
        update();
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setPen(Qt::black);
        p.setBrush(QColor(255,216,64));
        for (int i = 0; i < rows.size(); ++i) {
            if (!hints.matches(i)) continue;
            const auto label = QString::fromStdString(hints.label(i)).mid(hints.typed());
            QRect badge(6, rows[i].point.y()-fontMetrics().height()/2,
                        fontMetrics().horizontalAdvance(label)+10, fontMetrics().height()+2);
            p.drawRoundedRect(badge, 3, 3);
            p.drawText(badge, Qt::AlignCenter, label);
        }
    }
    SidebarTreeView* view;
    bool inverted;
    QVector<Row> rows;
    LinkHints hints{0};
};

int commandKey(int key)
{
    if (key < 0x410 || key > 0x42f) return key;
    const auto russian = QStringLiteral("ЙЦУКЕНГШЩЗФЫВАПРОЛДЯЧСМИТЬ");
    const auto index = russian.indexOf(QChar(ushort(key)));
    return index < 0 ? key : QStringLiteral("QWERTYUIOPASDFGHJKLZXCVBNM").at(index).unicode();
}
}

class VimNavigation final : public QObject {
    NavigationUiController& nav;
    MainWindow& win;
    QPointer<ZoneFrame> frame;
    QPointer<SidebarHints> sidebarHints;
    bool enabled = false;
    int insertKey = 0;

    SidebarTreeView* sidebar() const
    {
        if (win.recentChannels && win.recentChannels->isVisible()) return win.recentChannels;
        return nav.channelTree && nav.channelTree->isVisible() ? nav.channelTree : nullptr;
    }
    ChatArea* dock() const
    {
        return nav.threadStack && nav.threadStack->isVisible()
            ? qobject_cast<ChatArea*>(nav.threadStack->currentWidget()) : nullptr;
    }
    void cancel()
    {
        delete sidebarHints.data();
        if (frame) { frame->pending = false; frame->update(); }
    }
    void focus(QWidget* zone, bool typing = false, bool move = true)
    {
        if (!zone || !zone->isVisible()) return;
        cancel();
        if (!frame || frame->zone != zone) {
            delete frame.data();
            frame = new ZoneFrame(zone);
        }
        frame->typing = typing;
        frame->raise();
        frame->update();
        if (move) zone->setFocus(Qt::ShortcutFocusReason);
    }
    static ChatLogWidget* logFor(ChatArea* area)
    {
        return area->findChild<ChatLogWidget*>(QStringLiteral("listWidget"));
    }
    static OutgoingPostCreator* composerFor(ChatArea* area)
    {
        return area->findChild<OutgoingPostCreator*>(QStringLiteral("outgoingPostCreator"));
    }
    void timeline(ChatArea* area)
    {
        if (area && area->isVisible()) focus(logFor(area));
        else if (nav.mainStack && nav.mainStack->isVisible()) focus(nav.mainStack);
        else focus(sidebar());
    }
    void follow(int selected, Qt::KeyboardModifiers mods)
    {
        auto* tree = sidebarHints->view;
        const auto row = sidebarHints->rows.at(selected);
        const bool tab = sidebarHints->inverted != mods.testFlag(Qt::ShiftModifier);
        cancel();
        if (!row.index.isValid() || !tree->isVisible() || tree->indexAt(row.point) != row.index) return;
        const auto current = snapshot(tree, row.index);
        if (current.account != row.account || current.channel != row.channel
            || current.thread != row.thread || current.point != row.point) return;
        auto* item = tree->itemFromIndex(row.index);
        if (mods.testFlag(Qt::ControlModifier)) {
            emit tree->customContextMenuRequested(row.point);
            return;
        }
        const bool activity = tree == win.recentChannels;
        if (!tab) {
            if (activity) win.recentChannels->activateItem(item);
            else nav.channelTree->activateChannelItem(item);
            return;
        }
        auto* owner = activity ? win.recentChannels->sources_.account(row.account)
                               : nav.channelTree->accountForId(row.account);
        if (!owner || row.channel.isEmpty()) return;
        if (row.thread.isEmpty()) owner->navigation().openChannelInTab(row.channel);
        else if (auto* entry = owner->following().findEntry(row.channel, row.thread)) {
            if (entry->synthetic) owner->navigation().openPostInTab(row.thread);
            else owner->navigation().openThreadInTab(row.channel, row.thread);
        }
    }

    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (!enabled || nav.shuttingDown) return false;
        const auto type = event->type();
        if (type == QEvent::InputMethod && frame && !frame->typing
            && object == frame->zone && qobject_cast<OutgoingPostCreator*>(object)) {
            event->accept();
            return true;
        }
        if (frame && ((type == QEvent::Resize && object == frame->parentWidget())
                      || ((type == QEvent::Move || type == QEvent::Resize) && frame->zone
                          && (object == frame->zone || object == frame->zone->parentWidget())))) {
            frame->updateBounds();
            if (sidebarHints && type == QEvent::Resize) sidebarHints->rebuild();
        }
        if (type != QEvent::KeyPress && type != QEvent::ShortcutOverride && type != QEvent::KeyRelease
            && type != QEvent::MouseButtonPress && type != QEvent::FocusIn && type != QEvent::Show
            && type != QEvent::Hide && type != QEvent::WindowDeactivate) return false;
        auto* w = qobject_cast<QWidget*>(object);
        if (!w || QApplication::activePopupWidget() || QApplication::activeModalWidget()) return false;
        const bool detached = w->window() != &win;
        auto* main = detached ? nav.escapeThread(w) : nav.centralTabArea();
        if (detached && !main) return false;
        auto* right = detached ? nullptr : dock();
        if (type == QEvent::WindowDeactivate) { cancel(); insertKey = 0; return false; }
        if (type == QEvent::Hide) {
            if (frame && frame->zone == w) {
                cancel();
                QTimer::singleShot(0, this, [this] {
                    if (enabled && !nav.shuttingDown && win.isVisible()
                        && (!frame || !frame->isVisible()))
                        timeline(nav.centralTabArea());
                });
            }
            return false;
        }
        if (type == QEvent::Show) {
            if (w == &win || w == main || w == right) {
                QPointer<QWidget> shown(w);
                QTimer::singleShot(0, this, [this, shown] {
                    if (enabled && !nav.shuttingDown && shown && shown->isVisible())
                        timeline(shown == &win ? nav.centralTabArea() : qobject_cast<ChatArea*>(shown.data()));
                });
            }
            return false;
        }
        const auto contains = [](QWidget* parent, QWidget* child) {
            return parent && child && (parent == child || parent->isAncestorOf(child));
        };
        if (type == QEvent::FocusIn || type == QEvent::MouseButtonPress) {
            const bool click = type == QEvent::MouseButtonPress;
            if (click) cancel();
            if (contains(win.channelTabs, w)) {
                if (sidebar()) focus(sidebar(), false, false);
                else focus(win.channelTabs, false, false);
            }
            for (auto* area : {main, right}) {
                if (!area || !contains(area, w)) continue;
                auto* input = composerFor(area);
                if (contains(input, w)) {
                    if (click) focus(input, true, false);
                    else if (!frame || frame->zone != input) {
                        // Normal navigation often asks the editor for focus.
                        // Let a subsequent mouse press opt into typing first.
                        focus(logFor(area), false, false);
                        QPointer<OutgoingPostCreator> guard(input);
                        QTimer::singleShot(0, this, [this, guard] {
                            if (enabled && !nav.shuttingDown && guard && guard->hasFocus()
                                && frame && frame->zone && !frame->typing && frame->zone != guard.data())
                                frame->zone->setFocus(Qt::OtherFocusReason);
                        });
                    }
                } else if (contains(logFor(area), w)) focus(logFor(area), false, false);
            }
            return false;
        }
        if (!frame || !frame->isVisible() || frame->window() != w->window()) return false;
        auto* zone = frame->zone.data();
        if (!zone) return false;
        auto* area = contains(right, zone) ? right : contains(main, zone) ? main : nullptr;
        auto* input = area ? composerFor(area) : nullptr;
        if (qobject_cast<QLineEdit*>(w) || (w->testAttribute(Qt::WA_InputMethodEnabled)
            && !contains(input, w) && !qobject_cast<SidebarTreeView*>(w))) return false;
        auto* key = static_cast<QKeyEvent*>(event);
        const int code = commandKey(key->key());
        if (type == QEvent::KeyRelease) {
            if (insertKey == code && !key->isAutoRepeat()) insertKey = 0;
            return false;
        }
        if (insertKey && code == insertKey && key->isAutoRepeat()) {
            key->accept();
            return true;
        }
        const bool shift = key->modifiers() == Qt::ShiftModifier;
        const bool plain = !key->modifiers();
        const bool esc = plain && code == Qt::Key_Escape;
        const bool editor = zone == input;
        if (frame->typing) {
            if (!esc || !input || !input->canReplyInline() || input->isScheduledEditing()
                || input->isRecordingVoiceMessage()
                || !input->property(PostProps::ReplyToPostId).toString().isEmpty()) return false;
        }
        if (code == Qt::Key_Control || code == Qt::Key_Shift || code == Qt::Key_Alt || code == Qt::Key_Meta)
            return false;
        int motion = -1;
        if (!editor && !frame->pending && !sidebarHints) {
            const QKeySequence stroke(code | int(key->modifiers()));
            for (int i = 0; i < 4; ++i)
                if (stroke == VimOptions::binding(i)) motion = i;
        }
        const bool history = !detached && key->modifiers() == Qt::ControlModifier
            && (code == Qt::Key_O || code == Qt::Key_I);
        const bool newest = area && !editor && shift && code == Qt::Key_G;
        const bool prefix = plain && code == Qt::Key_G;
        const bool insert = area && (plain || shift) && code == Qt::Key_I;
        const bool hints = !editor && (plain || shift) && code == Qt::Key_F;
        const bool find = area && !editor && plain && code == Qt::Key_Slash;
        const bool editing = editor && (key->matches(QKeySequence::Paste) || key->matches(QKeySequence::Cut)
            || key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)
            || code == Qt::Key_Backspace || code == Qt::Key_Delete || code == Qt::Key_Return
            || code == Qt::Key_Enter);
        if (!history && !editing && !sidebarHints && !frame->pending && motion < 0 && !newest && !prefix && !insert && !hints && !find
            && !(editor && (esc || plain || shift))) {
            // Let window shortcuts resolve first. Unclaimed keys must not
            // reach the tree's incremental search or row activation handlers.
            if (type == QEvent::KeyPress && !esc && code != Qt::Key_Tab && code != Qt::Key_Backtab
                && (w == nav.channelTree || w == win.recentChannels)) {
                key->accept();
                return true;
            }
            return false;
        }
        key->accept();
        if (type == QEvent::ShortcutOverride || (key->isAutoRepeat() && motion < 0)) return true;
        if (sidebarHints) {
            if (esc) cancel();
            else if (code == Qt::Key_Backspace) sidebarHints->hints.backspace();
            else {
                const int selected = sidebarHints->hints.type(code);
                if (selected >= 0) follow(selected, key->modifiers());
            }
            if (sidebarHints) sidebarHints->update();
        } else if (frame->pending) {
            cancel();
            if (esc || (!plain && !shift)) return true;
            if (code == Qt::Key_T && !detached) {
                if (shift) nav.activatePreviousTab(); else nav.activateNextTab();
                timeline(nav.centralTabArea());
            } else if (plain && code == Qt::Key_I && input) focus(input);
            else if (plain && !detached) {
                if (code == Qt::Key_C || code == Qt::Key_A || code == Qt::Key_S) {
                    if (code == Qt::Key_C) win.showChannelsSidebar();
                    if (code == Qt::Key_A) win.channelTabs->setCurrentWidget(win._unreadPage);
                    if (sidebar()) focus(sidebar()); else focus(win.channelTabs);
                } else if (code == Qt::Key_M) timeline(main);
                else if (code == Qt::Key_L) {
                    if (contains(win.channelTabs, zone)) timeline(main);
                    else if (area != right && right) timeline(right);
                } else if (code == Qt::Key_H) {
                    if (right && area == right) timeline(main);
                    else if (!contains(win.channelTabs, zone)) {
                        if (sidebar()) focus(sidebar()); else focus(win.channelTabs);
                    }
                }
            }
        } else if (history) {
            if (code == Qt::Key_O) nav.goBack();
            else nav.goForward();
        } else if (prefix) { frame->pending = true; frame->update(); }
        else if (esc && frame->typing) focus(input);
        else if (esc) timeline(area);
        else if (insert) { insertKey = code; focus(input, true); }
        else if (newest) area->goToNewest();
        else if (find) area->openFind();
        else if (hints) {
            if (area) area->openLinkHints(true, shift);
            else if (sidebar()) sidebarHints = new SidebarHints(sidebar(), shift);
        } else if (motion >= 0) {
            const int delta = (motion % 2 ? -1 : 1) * (motion < 2 ? 60 : zone->height()/2);
            if (area) logFor(area)->scrollByUserStep(delta);
            else if (auto* tree = sidebar()) {
                auto* bar = tree->verticalScrollBar();
                const int unit = tree->verticalScrollMode() == QAbstractItemView::ScrollPerPixel
                    ? 1 : qMax(1, tree->sizeHintForRow(0));
                bar->setValue(bar->value() + qRound(double(delta)/unit));
            }
        }
        return true;
    }
public:
    explicit VimNavigation(NavigationUiController& owner)
        : QObject(&owner), nav(owner), win(owner.window)
    {
        const auto apply = [this] {
            enabled = VimOptions::enabled()->value().toBool();
            cancel();
            delete frame.data();
            if (enabled && !nav.shuttingDown) timeline(nav.centralTabArea());
            else insertKey = 0;
        };
        connect(VimOptions::enabled(), &MLOptionObject::changed, this, apply);
        apply();
        qApp->installEventFilter(this);
    }
};

void NavigationUiController::setupVimNavigation()
{
    new VimNavigation(*this);
}
}
