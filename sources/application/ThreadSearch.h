// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>

namespace Mattermost {

class BackendChannel;
class PostRepository;

// A cursor over matches in one thread, newest reply first.
class ThreadSearch final : public QObject
{
    Q_OBJECT
public:
    ThreadSearch(PostRepository& posts, BackendChannel& channel, QString rootId, QObject* parent);

    void start(const QString& query);
    void clear();
    void next();
    void previous();
    bool canNext() const;
    bool canPrevious() const { return selected > 0 && !pending; }
    bool searching() const { return pending; }
    bool started() const { return !term.isEmpty(); }
    bool failed() const { return error; }
    bool complete() const { return exhausted; }
    int matchNumber() const { return selected + 1; }
    int matchCount() const { return matches.size(); }

signals:
    void changed();
    void matchSelected(const QString& postId);

private:
    void loadNextPage();
    void select(int index);

    PostRepository& repository;
    QPointer<BackendChannel> channel;
    const QString root;
    QString term, cursor, rootMessage;
    uint64_t cursorTime = 0;
    quint64 generation = 0;
    QStringList matches;
    int selected = -1;
    bool pending = false;
    bool exhausted = false;
    bool error = false;
};

} // namespace Mattermost
