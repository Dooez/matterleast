#include "ContextMenus.h"
#include "navigation/VimOptions.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QTimer>
#include <QToolButton>
#include <algorithm>

namespace Mattermost::ContextMenus {
namespace {
struct Entry {
    int groups;
    const char* id;
    const char* title;
    const char* initial = "";
    bool hiddenByDefault = false;
};

constexpr Entry entries[] = {
    {Hover, "reaction", QT_TRANSLATE_NOOP("ContextMenus", "Add reaction")},
    {Hover, "openThread", QT_TRANSLATE_NOOP("ContextMenus", "Open thread")},
    {Hover, "reply", QT_TRANSLATE_NOOP("ContextMenus", "Reply")},
    {Hover, "follow", QT_TRANSLATE_NOOP("ContextMenus", "Follow / unfollow thread")},
    {Hover, "save", QT_TRANSLATE_NOOP("ContextMenus", "Save / unsave message")},
    {Hover, "more", QT_TRANSLATE_NOOP("ContextMenus", "More actions")},
    {Message, "image", QT_TRANSLATE_NOOP("ContextMenus", "Copy image")},
    {Message, "saveImage", QT_TRANSLATE_NOOP("ContextMenus", "Save image as…")},
    {Message, "attachment", QT_TRANSLATE_NOOP("ContextMenus", "Save attachment as…")},
    {Message, "all", QT_TRANSLATE_NOOP("ContextMenus", "Save all attachments…")},
    {Message, "quote", QT_TRANSLATE_NOOP("ContextMenus", "Quote selection")},
    {Message, "reply", QT_TRANSLATE_NOOP("ContextMenus", "Reply"), "R"},
    {Message, "openThread", QT_TRANSLATE_NOOP("ContextMenus", "Open thread"), "T"},
    {Message, "openCurrentTab", QT_TRANSLATE_NOOP("ContextMenus", "Open in current tab"), "", true},
    {Message, "openTab", QT_TRANSLATE_NOOP("ContextMenus", "Open in new tab")},
    {Message, "edit", QT_TRANSLATE_NOOP("ContextMenus", "Edit"), "E"},
    {Message, "delete", QT_TRANSLATE_NOOP("ContextMenus", "Delete")},
    {Message, "copyLink", QT_TRANSLATE_NOOP("ContextMenus", "Copy link to clipboard")},
    {Message, "forward", QT_TRANSLATE_NOOP("ContextMenus", "Forward"), "F"},
    {Message, "messageLink", QT_TRANSLATE_NOOP("ContextMenus", "Copy message link"), "L"},
    {Message, "selection", QT_TRANSLATE_NOOP("ContextMenus", "Copy selected text")},
    {Message, "copy", QT_TRANSLATE_NOOP("ContextMenus", "Copy message text")},
    {Message, "unread", QT_TRANSLATE_NOOP("ContextMenus", "Mark as unread"), "U"},
    {Message, "follow", QT_TRANSLATE_NOOP("ContextMenus", "Follow / unfollow thread"), "Shift+T"},
    {Message, "save", QT_TRANSLATE_NOOP("ContextMenus", "Save / unsave message"), "S"},
    {Message, "reminder", QT_TRANSLATE_NOOP("ContextMenus", "Remind me")},
    {Message, "pin", QT_TRANSLATE_NOOP("ContextMenus", "Pin / unpin message"), "P"},
    {Message, "cancel", QT_TRANSLATE_NOOP("ContextMenus", "Cancel unsent message")},
    {Message, "profile", QT_TRANSLATE_NOOP("ContextMenus", "View profile")},
    {Channel | Direct, "threadMode", QT_TRANSLATE_NOOP("ContextMenus", "Thread display mode")},
    {Channel | Direct, "openConversationInTabAction", QT_TRANSLATE_NOOP("ContextMenus", "Open in new tab")},
    {Channel | Direct, "tabPinAction", QT_TRANSLATE_NOOP("ContextMenus", "Pin / unpin tab")},
    {Channel | Direct, "searchConversationAction", QT_TRANSLATE_NOOP("ContextMenus", "Search in conversation")},
    {Thread, "copyConversationReferenceAction", QT_TRANSLATE_NOOP("ContextMenus", "Copy reference")},
    {Thread, "copyConversationLinkAction", QT_TRANSLATE_NOOP("ContextMenus", "Copy link to thread")},
    {Thread, "tabPinAction", QT_TRANSLATE_NOOP("ContextMenus", "Pin / unpin tab")},
    {Thread, "searchConversationAction", QT_TRANSLATE_NOOP("ContextMenus", "Find in thread")},
    {Channel | Direct, "copyConversationReferenceAction", QT_TRANSLATE_NOOP("ContextMenus", "Copy reference")},
    {Channel | Direct, "copyConversationLinkAction", QT_TRANSLATE_NOOP("ContextMenus", "Copy link to chat")},
    {Channel | Direct, "toggleConversationFavoriteAction", QT_TRANSLATE_NOOP("ContextMenus", "Add to / remove from Favorites")},
    {Channel | Direct, "toggleConversationMuteAction", QT_TRANSLATE_NOOP("ContextMenus", "Notifications")},
    {Channel | Direct, "moveConversationToCategoryMenu", QT_TRANSLATE_NOOP("ContextMenus", "Move to category")},
    {Channel | Direct, "removeConversationFromCategoryAction", QT_TRANSLATE_NOOP("ContextMenus", "Remove from category")},
    {Channel, "viewChannelDetailsAction", QT_TRANSLATE_NOOP("ContextMenus", "View channel details")},
    {Channel, "viewChannelMembersAction", QT_TRANSLATE_NOOP("ContextMenus", "View channel members")},
    {Channel, "addChannelMemberAction", QT_TRANSLATE_NOOP("ContextMenus", "Add user to channel…")},
    {Channel, "editChannelTopicAction", QT_TRANSLATE_NOOP("ContextMenus", "Edit channel topic…")},
    {Channel, "editChannelPropertiesAction", QT_TRANSLATE_NOOP("ContextMenus", "Edit channel properties…")},
    {Channel, "leaveConversationAction", QT_TRANSLATE_NOOP("ContextMenus", "Leave channel")},
    {Thread, "openAgentThreadChatAction", QT_TRANSLATE_NOOP("ContextMenus", "Open AI chat…")},
    {Direct, "viewConversationProfileAction", QT_TRANSLATE_NOOP("ContextMenus", "View profile (direct messages)")},
    {Direct, "convertGroupMessageAction", QT_TRANSLATE_NOOP("ContextMenus", "Convert to private channel (group messages)…")},
};

struct Section { Group group; const char* id; const char* title; };
constexpr Section sections[] = {
    {Hover, "hover", QT_TRANSLATE_NOOP("ContextMenus", "Message hover")},
    {Message, "message", QT_TRANSLATE_NOOP("ContextMenus", "Message")},
    {Channel, "channel", QT_TRANSLATE_NOOP("ContextMenus", "Channel")},
    {Thread, "thread", QT_TRANSLATE_NOOP("ContextMenus", "Thread")},
    {Direct, "direct", QT_TRANSLATE_NOOP("ContextMenus", "Direct/group message")}
};

QString text(const char* label) { return QCoreApplication::translate("ContextMenus", label); }
QString path(Group group, const char* id)
{
    for (const auto& section : sections)
        if (group == section.group) return QString::fromLatin1(section.id) + '/' + QLatin1String(id);
    return {};
}

QKeySequence binding(const QVariantMap& values, const QString& name, const Entry& entry)
{
    return QKeySequence::fromString(values.value(name, QString::fromLatin1(entry.initial)).toString(),
                                    QKeySequence::PortableText);
}

QString display(const QKeySequence& sequence)
{
    if (sequence.isEmpty()) return {};
    const int key = VimOptions::chord(sequence, 0);
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return QString(QChar(ushort(key))).toLower();
    const int letter = key & ~int(Qt::ShiftModifier);
    if (letter >= Qt::Key_A && letter <= Qt::Key_Z) return QString(QChar(ushort(letter)));
    return sequence.toString(QKeySequence::NativeText);
}

QStringList defaultOrder(Group group)
{
    QStringList result;
    for (const auto& entry : entries)
        if (entry.groups & group) result.append(QString::fromLatin1(entry.id));
    return result;
}

struct Choice {
    bool hidden = false;
    QKeySequence shortcut;
    int position = 0;
};

// Parse once per settings change, including when a shared toolbar changes rows.
class Choices final : public QObject {
public:
    MLOptionObject* const option;
    QHash<int, QHash<QString, Choice>> groups;
    explicit Choices(MLOptionObject* source) : QObject(source), option(source)
    {
        const auto reload = [this] {
            const auto values = option->value().toMap();
            for (const auto& section : sections) {
                auto& actions = groups[section.group];
                auto order = values.value(path(section.group, "order")).toStringList();
                for (const auto& id : defaultOrder(section.group))
                    if (!order.contains(id)) order.append(id);
                for (const auto& entry : entries) {
                    if (!(entry.groups & section.group)) continue;
                    const auto name = path(section.group, entry.id);
                    actions.insert(QString::fromLatin1(entry.id),
                        {values.value(name + "/hidden", entry.hiddenByDefault).toBool(), binding(values, name, entry),
                         int(order.indexOf(QString::fromLatin1(entry.id)))});
                }
            }
        };
        reload();
        connect(option, &MLOptionObject::changed, this, reload);
    }
};

const Choices& cache()
{
    static const auto* instance = new Choices(MLOptions::instance()->optionObject<QVariantMap>(
        QStringLiteral("navigation/contextMenus")));
    return *instance;
}

const QHash<QString, Choice>& choices(Group group)
{
    return cache().groups.constFind(group).value();
}

class MenuKeys final : public QObject {
    QMenu& menu;
    Group group;
    std::function<Group()> resolveGroup;
    QHash<int, QPointer<QAction>> keys;
    QVector<QPointer<QAction>> hidden;
    QVector<QMetaObject::Connection> labels;

    void restore()
    {
        for (auto connection : labels) disconnect(connection);
        labels.clear();
        for (auto action : keys)
            if (action) action->setText(action->text().section('\t', 0, 0));
        keys.clear();
        for (auto action : hidden)
            if (action) action->setVisible(true);
        hidden.clear();
    }

    void reorder(const QHash<QString, Choice>& actions)
    {
        // Keep separators and plugin actions in their existing slots.
        const auto original = menu.actions();
        QVector<QPair<int, QAction*>> ordered;
        QVector<int> positions;
        for (int i = 0; i < original.size(); ++i) {
            auto* action = original.at(i);
            const auto it = actions.constFind(actionId(action));
            if (it == actions.cend()) continue;
            positions.append(i);
            ordered.append(qMakePair(it->position, action));
        }
        if (std::is_sorted(ordered.cbegin(), ordered.cend(),
                           [](const auto& a, const auto& b) { return a.first < b.first; })) return;
        std::stable_sort(ordered.begin(), ordered.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        auto target = original;
        for (int i = 0; i < positions.size(); ++i) target[positions[i]] = ordered[i].second;
        for (int i = int(positions.size()) - 1; i >= 0; --i) {
            const auto pos = positions[i];
            menu.insertAction(target.value(pos + 1), target.at(pos));
        }
    }

    QString actionId(QAction* action) const
    {
        return group == Message ? action->property("contextEntry").toString() : action->objectName();
    }

    void prepare()
    {
        if (resolveGroup) group = resolveGroup();
        const auto& actions = choices(group);
        reorder(actions);
        for (auto* action : menu.actions()) {
            if (!action->isVisible() || action->isSeparator()) continue;
            const auto it = actions.constFind(actionId(action));
            if (it == actions.cend()) continue;
            if (it->hidden) {
                hidden.append(action);
                action->setVisible(false);
                continue;
            }
            if (it->shortcut.isEmpty()) continue;
            keys.insert(VimOptions::chord(it->shortcut, 0), action);
            const auto decorate = [action, suffix = display(it->shortcut)] {
                if (!action->text().contains('\t'))
                    action->setText(action->text() + '\t' + suffix);
            };
            decorate();
            labels.append(connect(action, &QAction::changed, this, decorate));
        }
        // Qt skips both Show and aboutToHide when no actions remain.
        if (menu.isEmpty()) QTimer::singleShot(0, this, [this] {
            if (!menu.isVisible()) restore();
        });
    }

    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride) return false;
        auto* key = static_cast<QKeyEvent*>(event);
        auto action = keys.value(VimOptions::eventStroke(*key));
        if (!action || !action->isVisible() || !action->isEnabled()) return false;
        key->accept();
        if (event->type() == QEvent::ShortcutOverride || key->isAutoRepeat()) return true;
        if (action->menu()) {
            menu.setActiveAction(action);
        } else {
            menu.close();
            if (action) action->trigger();
        }
        return true;
    }
public:
    MenuKeys(QMenu& target, Group scope, std::function<Group()> resolve)
        : QObject(&target), menu(target), group(scope), resolveGroup(std::move(resolve))
    {
        menu.installEventFilter(this);
        connect(preferences(), &MLOptionObject::changed, this, [this] {
            if (!menu.isVisible()) restore();
        });
        connect(&menu, &QMenu::aboutToShow, this, &MenuKeys::prepare);
        connect(&menu, &QMenu::aboutToHide, this, &MenuKeys::restore);
    }
};
}

MLOptionObject* preferences()
{
    return cache().option;
}

int hoverPosition(const char* id)
{
    const auto item = choices(Hover).value(QString::fromLatin1(id));
    return item.hidden ? -1 : item.position;
}

void install(QMenu& menu, Group group, std::function<Group()> resolve)
{
    new MenuKeys(menu, group, std::move(resolve));
}

struct Page::Row : QCheckBox {
    const Entry& entry;
    Group group;
    QKeySequenceEdit* edit = nullptr;
    QLabel* label = nullptr;
    QPushButton* clear = nullptr;
    QToolButton* up = nullptr;
    QToolButton* down = nullptr;
    Row(const Entry& item, Group scope, QWidget* parent)
        : QCheckBox(parent), entry(item), group(scope)
    {
        setObjectName(path(group, entry.id));
        setAccessibleName(ContextMenus::text(entry.title));
    }
};

void Page::arrange(Group group)
{
    int index = 0;
    Row* previous = nullptr;
    for (auto* row : rows) {
        if (row->group != group) continue;
        auto* grid = static_cast<QGridLayout*>(row->parentWidget()->layout());
        if (previous) QWidget::setTabOrder(previous->down, row);
        row->up->setEnabled(previous != nullptr);
        row->down->setEnabled(true);
        grid->addWidget(row, ++index, 0);
        grid->addWidget(row->label, index, 1);
        if (row->edit) {
            QWidget::setTabOrder(row, row->edit);
            QWidget::setTabOrder(row->edit, row->clear);
            grid->addWidget(row->edit, index, 2);
            grid->addWidget(row->clear, index, 3);
        }
        QWidget::setTabOrder(row->clear ? static_cast<QWidget*>(row->clear) : row, row->up);
        QWidget::setTabOrder(row->up, row->down);
        grid->addWidget(row->up, index, 4);
        grid->addWidget(row->down, index, 5);
        previous = row;
    }
    if (previous) previous->down->setEnabled(false);
}

Page::Page(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    auto* choice = new QComboBox(this);
    choice->setObjectName(QStringLiteral("contextMenuGroup"));
    choice->setAccessibleName(text("Menu"));
    layout->addWidget(choice);
    auto* pages = new QStackedWidget(this);
    layout->addWidget(pages);
    const auto values = preferences()->value().toMap();
    for (const auto& section : sections) {
        choice->addItem(text(section.title));
        auto* scroll = new QScrollArea(pages);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        pages->addWidget(scroll);
        auto* body = new QWidget(scroll);
        scroll->setWidget(body);
        auto* grid = new QGridLayout(body);
        grid->setColumnStretch(1, 1);
        grid->addWidget(new QLabel(text("Show"), body), 0, 0);
        grid->addWidget(new QLabel(text("Action"), body), 0, 1);
        if (section.group != Hover) grid->addWidget(new QLabel(text("Shortcut"), body), 0, 2);
        QVector<const Entry*> ordered;
        for (const auto& entry : entries)
            if (entry.groups & section.group) ordered.append(&entry);
        const auto& actions = choices(section.group);
        std::sort(ordered.begin(), ordered.end(), [&actions](const Entry* a, const Entry* b) {
            return actions.value(QString::fromLatin1(a->id)).position
                < actions.value(QString::fromLatin1(b->id)).position;
        });
        for (const auto* item : ordered) {
            const auto& entry = *item;
            auto* row = new Row(entry, section.group, body);
            rows.append(row);
            row->setChecked(!actions.value(QString::fromLatin1(entry.id)).hidden);
            row->label = new QLabel(text(entry.title), body);
            row->label->setWordWrap(true);
            row->label->setBuddy(row);
            const auto moveButton = [this, row, body, scroll](int delta) {
                auto* button = new QToolButton(body);
                button->setArrowType(delta < 0 ? Qt::UpArrow : Qt::DownArrow);
                button->setObjectName(row->objectName() + (delta < 0 ? "/up" : "/down"));
                button->setToolTip(delta < 0 ? QCoreApplication::translate("ContextMenus", "Move up")
                                             : QCoreApplication::translate("ContextMenus", "Move down"));
                button->setAccessibleName(button->toolTip() + ' ' + row->label->text());
                connect(button, &QToolButton::clicked, this, [this, row, scroll, delta] {
                    const int from = int(rows.indexOf(row));
                    const int to = from + delta;
                    if (!rows.value(to) || rows.at(to)->group != row->group) return;
                    rows.move(from, to);
                    arrange(row->group);
                    row->parentWidget()->layout()->activate();
                    scroll->ensureWidgetVisible(row);
                });
                return button;
            };
            row->up = moveButton(-1);
            row->down = moveButton(1);
            if (section.group == Hover) continue;
            auto* edit = new QKeySequenceEdit(binding(values, row->objectName(), entry), body);
            row->edit = edit;
            edit->setAccessibleName(ContextMenus::text(entry.title));
            edit->setObjectName(row->objectName() + "/key");
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
            edit->setMaximumSequenceLength(1);
#endif
            auto* clear = new QPushButton(text("Clear"), body);
            row->clear = clear;
            clear->setAutoDefault(false);
            clear->setAccessibleName(text("Clear") + ' ' + text(entry.title));
            connect(clear, &QPushButton::clicked, edit, &QKeySequenceEdit::clear);
            for (QWidget* control : {static_cast<QWidget*>(edit), static_cast<QWidget*>(clear)}) {
                control->setEnabled(row->isChecked());
                connect(row, &QCheckBox::toggled, control, &QWidget::setEnabled);
            }
        }
        arrange(section.group);
        grid->setRowStretch(int(ordered.size()) + 1, 1);
    }
    connect(choice, qOverload<int>(&QComboBox::currentIndexChanged), pages, &QStackedWidget::setCurrentIndex);
    auto* reset = new QPushButton(text("Reset to defaults"), this);
    reset->setObjectName(QStringLiteral("contextMenuReset"));
    reset->setAutoDefault(false);
    layout->addWidget(reset, 0, Qt::AlignLeft);
    connect(reset, &QPushButton::clicked, this, [this, choice] {
        const auto group = sections[choice->currentIndex()].group;
        auto first = std::find_if(rows.begin(), rows.end(), [group](Row* row) { return row->group == group; });
        const auto last = std::find_if(first, rows.end(), [group](Row* row) { return row->group != group; });
        std::sort(first, last, [](Row* a, Row* b) { return &a->entry < &b->entry; });
        arrange(group);
        for (auto* row : rows) {
            if (row->group != group) continue;
            row->setChecked(!row->entry.hiddenByDefault);
            if (row->edit) row->edit->setKeySequence(binding({}, {}, row->entry));
        }
    });
}

bool Page::validate()
{
    QSet<QString> used;
    for (auto* row : rows) {
        if (!row->edit) continue;
        const auto sequence = VimOptions::normalize(row->edit->keySequence());
        if (sequence.isEmpty()) continue;
        const auto key = VimOptions::chord(sequence, 0);
        const auto identity = QString::number(row->group) + '/' + QString::number(key);
        if (sequence.count() != 1 || key == Qt::Key_Escape || key == Qt::Key_Return
            || key == Qt::Key_Enter || key == Qt::Key_Tab || key == Qt::Key_Backtab
            || (key >= Qt::Key_Home && key <= Qt::Key_PageDown)
            || (row->isChecked() && used.contains(identity))) {
            QMessageBox::warning(this, text("Context menus"), text(row->entry.title) + "\n"
                + text("Use one shortcut per visible action. Menu navigation keys are reserved."));
            return false;
        }
        if (row->isChecked()) used.insert(identity);
    }
    return true;
}

void Page::apply()
{
    QVariantMap values;
    for (const auto& section : sections) {
        QStringList order;
        for (const auto* row : rows)
            if (row->group == section.group) order.append(QString::fromLatin1(row->entry.id));
        if (order != defaultOrder(section.group)) values.insert(path(section.group, "order"), order);
    }
    for (auto* row : rows) {
        const auto name = row->objectName();
        if (row->isChecked() == row->entry.hiddenByDefault)
            values.insert(name + "/hidden", !row->isChecked());
        if (!row->edit) continue;
        const auto key = VimOptions::normalize(row->edit->keySequence());
        if (key != binding({}, {}, row->entry)) values.insert(name, key.toString(QKeySequence::PortableText));
    }
    preferences()->setValue(values);
}
} // namespace Mattermost::ContextMenus
