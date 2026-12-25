#pragma once
#include <QWidget>
#include <QVector>
#include <functional>

class QMenu;
namespace Mattermost {
class MLOptionObject;
namespace ContextMenus {
enum Group { Hover = 1, Message = 2, Channel = 4, Thread = 8, Direct = 16 };
MLOptionObject* preferences();
int hoverPosition(const char* id);
bool threadComboUsesNewTab();
void install(QMenu& menu, Group group, std::function<Group()> resolve = {});

class Page final : public QWidget {
public:
    explicit Page(QWidget* parent);
    bool validate();
    void apply();
private:
    struct Row;
    QVector<Row*> rows;
    void arrange(Group group);
};
}
}
