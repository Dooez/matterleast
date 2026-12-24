#include "NavigationUiController.h"
#include "VimOptions.h"
#include "ui/ShortcutBindings.h"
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
#include <QLayout>
#include <QLabel>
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
        if (qobject_cast<ChatLogWidget*>(target) || qobject_cast<OutgoingPostCreator*>(target)) {
            for (auto* parent = target->parentWidget(); parent; parent = parent->parentWidget())
                if (qobject_cast<ChatArea*>(parent)) return parent;
        }
        return target;
    }
    explicit ZoneFrame(QWidget* target) : QWidget(outlineParent(target)), zone(target)
    {
        if (qobject_cast<OutgoingPostCreator*>(target)) {
            panel = parentWidget()->findChild<QLayout*>(QStringLiteral("composerPanelLayout"));
            if (panel) {
                // Keep the mode label above the panel, clear of the editor and buttons.
                composerBadge = new QLabel(parentWidget());
                composerBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
                composerBadge->setBackgroundRole(QPalette::Highlight);
                composerBadge->setForegroundRole(QPalette::HighlightedText);
                composerBadge->setAutoFillBackground(true);
                composerBadge->setContentsMargins(6, 1, 6, 1);
                composerBadge->setTextFormat(Qt::PlainText);
                composerBadge->hide();
            }
        }
        setObjectName(QStringLiteral("vimZone"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        updateBounds();
        show();
    }
    ~ZoneFrame() override { delete composerBadge.data(); }

    // Keep keyboard focus on the actual editor or timeline.
    QPointer<QWidget> zone;
    QPointer<QLayout> panel;
    QPointer<QLabel> composerBadge;
    QString modeText() const
    {
        return typing ? QStringLiteral("INSERT") : pending.toString(QKeySequence::NativeText);
    }
    void refresh()
    {
        if (composerBadge) {
            composerBadge->setText(modeText());
            composerBadge->adjustSize();
            composerBadge->move(qMax(0, geometry().right() - composerBadge->width()), qMax(0, y() - composerBadge->height()));
            composerBadge->setVisible(typing || !pending.isEmpty());
        }
        update();
    }
    void updateBounds()
    {
        if (!zone) return;
        auto bounds = parentWidget()->rect();
        if (panel)
            bounds = panel->geometry();
        else if (zone != parentWidget())
            bounds.setBottom(zone->mapTo(parentWidget(), zone->rect().bottomLeft()).y());
        setGeometry(bounds);
        if (panel) refresh();
    }
    bool typing = false;
    QKeySequence pending;
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setPen(QPen(palette().highlight(), 2, typing ? Qt::DashLine : Qt::SolidLine));
        p.drawRect(rect().adjusted(1, 1, -1, -1));
        if (!composerBadge && (!pending.isEmpty() || typing)) {
            const int top = zone && zone != parentWidget() ? zone->mapTo(parentWidget(), QPoint()).y() : 0;
            const auto text = modeText();
            const int w = qMin(width(), fontMetrics().horizontalAdvance(text) + 12);
            QRect badge(width()-w-2, top+2, w, fontMetrics().height()+2);
            p.fillRect(badge, palette().highlight());
            p.setPen(palette().highlightedText().color());
            p.drawText(badge, Qt::AlignCenter, text);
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

// The Russian layout puts a period on the US slash key. Check the
// physical key so a period on an English layout stays independently bindable.
bool slashPosition(const QKeyEvent& event)
{
#if defined(Q_OS_WIN)
    return event.nativeScanCode() == 0x35;
#elif defined(Q_OS_MACOS)
    return event.nativeVirtualKey() == 0x2c;
#else
    return event.nativeScanCode() == 61; // XKB AB10
#endif
}

}

class VimNavigation final : public QObject {
    NavigationUiController& nav;
    MainWindow& win;
    QPointer<ZoneFrame> frame;
    QPointer<SidebarHints> sidebarHints;
    bool enabled = false;
    int insertKey = 0;
    QKeySequence bindings[VimOptions::Count];
    QKeySequence switchKey = Shortcuts::sequence(Shortcuts::Switch);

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
        if (frame) { frame->pending = QKeySequence(); frame->refresh(); }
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
        frame->refresh();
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
        const bool tab = sidebarHints->inverted != mods.testFlag(VimOptions::modifier(VimOptions::ReverseTab));
        cancel();
        if (!row.index.isValid() || !tree->isVisible() || tree->indexAt(row.point) != row.index) return;
        const auto current = snapshot(tree, row.index);
        if (current.account != row.account || current.channel != row.channel
            || current.thread != row.thread || current.point != row.point) return;
        auto* item = tree->itemFromIndex(row.index);
        if (mods.testFlag(VimOptions::modifier(VimOptions::Menu))) {
            emit tree->customContextMenuRequested(row.point);
            return;
        }
        const bool activity = tree == win.recentChannels;
        if (!tab) {
            if (activity) {
                if (!win.recentChannels->activateItem(item)) return;
            } else nav.channelTree->activateChannelItem(item);
            win.clearSidebarSearch();
            return;
        }
        auto* owner = activity ? win.recentChannels->sources_.account(row.account)
                               : nav.channelTree->accountForId(row.account);
        if (!owner || row.channel.isEmpty()) return;
        if (row.thread.isEmpty()) owner->navigation().openChannelInTab(row.channel);
        else if (auto* entry = owner->following().findEntry(row.channel, row.thread)) {
            if (entry->synthetic) owner->navigation().openPostInTab(row.thread);
            else owner->navigation().openThreadInTab(row.channel, row.thread);
        } else return;
        win.clearSidebarSearch();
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
        if (frame && frame->panel && type == QEvent::LayoutRequest && object == frame->parentWidget()) {
            // The application filter runs before Qt lays out pinned tools and previews.
            QTimer::singleShot(0, frame.data(), &ZoneFrame::updateBounds);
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
            if (contains(win.channelTabs, w) || w == win.sidebarFilterEdit) {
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
        auto* key = static_cast<QKeyEvent*>(event);
        if (!detached && type != QEvent::KeyRelease
            && QKeySequence(key->key() | int(key->modifiers())) == switchKey) {
            key->accept();
            if (type == QEvent::KeyPress && !key->isAutoRepeat()) {
                cancel();
                win.focusSidebarSearch(true);
            }
            return true;
        }
        if (!frame || !frame->isVisible() || frame->window() != w->window()) return false;
        auto* zone = frame->zone.data();
        if (!zone) return false;
        auto* area = contains(right, zone) ? right : contains(main, zone) ? main : nullptr;
        auto* input = area ? composerFor(area) : nullptr;
        if (qobject_cast<QLineEdit*>(w) || (w->testAttribute(Qt::WA_InputMethodEnabled)
            && !contains(input, w) && !qobject_cast<SidebarTreeView*>(w))) return false;
        using namespace VimOptions;
        int code = commandKey(key->key());
        auto modifiers = key->modifiers();
        if (!frame->typing && !sidebarHints) {
            if (code == Qt::Key_Period && slashPosition(*key))
                code = Qt::Key_Slash;
            else if (modifiers == Qt::ShiftModifier && key->text() == QStringLiteral("/")) {
                code = Qt::Key_Slash;
                modifiers = Qt::NoModifier;
            }
        }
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
        const bool editor = zone == input;
        if (code == Qt::Key_Control || code == Qt::Key_Shift || code == Qt::Key_Alt || code == Qt::Key_Meta)
            return false;
        const int stroke = code | int(modifiers);
        const bool cancelKey = bindings[Cancel] == QKeySequence(stroke);
        if (frame->typing && (!cancelKey || !input || !input->canReplyInline() || input->isScheduledEditing()
            || input->isRecordingVoiceMessage()
            || !input->property(PostProps::ReplyToPostId).toString().isEmpty())) return false;

        const bool pending = !frame->pending.isEmpty();
        const auto sequence = append(frame->pending, stroke);
        int command = -1;
        bool prefix = false;
        if (!sidebarHints && !cancelKey) {
            for (int i = 0; i < Cancel; ++i) {
                if (bindings[i].isEmpty()) continue;
                if (editor && (i <= HalfUp || i == Newest || i == Find || i == Follow || i == FollowTab))
                    continue;
                if (!area && (i == Newest || i == Insert || i == AlternateInsert)) continue;
                if (i == Find && !area && !contains(win.channelTabs, zone)) continue;
                if (detached && ((i >= NextTab && i <= Right) || i == Back || i == Forward)) continue;
                const auto match = sequence.matches(bindings[i]);
                if (match == QKeySequence::PartialMatch) prefix = true;
                if (match == QKeySequence::ExactMatch) { command = i; break; }
            }
        }
        const bool movement = command >= Down && command <= HalfUp;
        const bool editing = editor && (key->matches(QKeySequence::Paste) || key->matches(QKeySequence::Cut)
            || key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)
            || code == Qt::Key_Backspace || code == Qt::Key_Delete || code == Qt::Key_Return
            || code == Qt::Key_Enter);
        if (!editing && !sidebarHints && !pending && !prefix && command < 0
            && !(editor && (cancelKey || plain || shift))) {
            // Let window shortcuts resolve first. Unclaimed keys must not
            // reach the tree's incremental search or row activation handlers.
            if (win.sidebarFilterEdit && !win.sidebarFilterEdit->text().isEmpty() && plain
                && (code == Qt::Key_Up || code == Qt::Key_Down || code == Qt::Key_Return || code == Qt::Key_Enter))
                return false;
            if (type == QEvent::KeyPress && code != Qt::Key_Escape && code != Qt::Key_Tab && code != Qt::Key_Backtab
                && (w == nav.channelTree || w == win.recentChannels)) {
                key->accept();
                return true;
            }
            return false;
        }
        key->accept();
        if (type == QEvent::ShortcutOverride || (key->isAutoRepeat() && (!movement || pending))) return true;
        if (cancelKey) {
            if (sidebarHints || pending) cancel();
            else if (frame->typing) focus(input);
            else timeline(area);
            return true;
        }
        if (sidebarHints) {
            if (bindings[HintBackspace] == QKeySequence(stroke)) sidebarHints->hints.backspace();
            else {
                const int selected = sidebarHints->hints.type(code);
                if (selected >= 0) follow(selected, key->modifiers());
            }
            if (sidebarHints) sidebarHints->update();
            return true;
        }
        if (prefix && command < 0) {
            frame->pending = sequence;
            frame->refresh();
            return true;
        }
        if (pending) cancel();
        if (command == Composer) {
            if (input) focus(input);
        } else if (command == Insert || command == AlternateInsert) {
            if (input) { insertKey = code; focus(input, true); }
        } else if (command == Newest) {
            area->goToNewest();
        } else if (command == Find) {
            if (area) area->openFind();
            else win.focusSidebarSearch(false);
        } else if (command == Follow || command == FollowTab) {
            if (area) area->openLinkHints(true, command == FollowTab);
            else if (sidebar()) sidebarHints = new SidebarHints(sidebar(), command == FollowTab);
        } else if (movement) {
            const int delta = (command == Up || command == HalfUp ? -1 : 1)
                * (command == Down || command == Up ? 60 : zone->height()/2);
            if (area) logFor(area)->scrollByUserStep(delta);
            else if (auto* tree = sidebar()) {
                auto* bar = tree->verticalScrollBar();
                const int unit = tree->verticalScrollMode() == QAbstractItemView::ScrollPerPixel
                    ? 1 : qMax(1, tree->sizeHintForRow(0));
                bar->setValue(bar->value() + qRound(double(delta)/unit));
            }
        } else if (!detached) {
            switch (command) {
            case Back: nav.goBack(); break;
            case Forward: nav.goForward(); break;
            case NextTab:
            case PreviousTab:
                if (command == PreviousTab) nav.activatePreviousTab(); else nav.activateNextTab();
                timeline(nav.centralTabArea());
                break;
            case Channels:
            case Activity:
            case Sidebar:
                if (command == Channels) win.showChannelsSidebar();
                if (command == Activity) win.channelTabs->setCurrentWidget(win._unreadPage);
                if (sidebar()) focus(sidebar()); else focus(win.channelTabs);
                break;
            case Main: timeline(main); break;
            case Right:
                if (contains(win.channelTabs, zone)) timeline(main);
                else if (area != right && right) timeline(right);
                break;
            case Left:
                if (right && area == right) timeline(main);
                else if (!contains(win.channelTabs, zone)) {
                    if (sidebar()) focus(sidebar()); else focus(win.channelTabs);
                }
                break;
            }
        }
        return true;
    }
public:
    explicit VimNavigation(NavigationUiController& owner)
        : QObject(&owner), nav(owner), win(owner.window)
    {
        connect(Shortcuts::option(Shortcuts::Switch), &MLOptionObject::changed, this, [this] {
            switchKey = Shortcuts::sequence(Shortcuts::Switch);
        });
        for (int i = 0; i < VimOptions::Count; ++i) {
            bindings[i] = VimOptions::binding(i);
            connect(VimOptions::option(i), &MLOptionObject::changed, this, [this, i] {
                bindings[i] = VimOptions::binding(i);
                cancel();
            });
        }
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
