// SPDX-License-Identifier: MIT
#include "ThreadSearch.h"

#include <QTimer>

#include "backend/PostRepository.h"
#include "backend/types/BackendChannel.h"
#include "chat-area/QuotedReplyFormat.h"

namespace Mattermost {

ThreadSearch::ThreadSearch(PostRepository& posts, BackendChannel& channel, QString rootId, QObject* parent)
    : QObject(parent), repository(posts), channel(&channel), root(std::move(rootId))
{
}

void ThreadSearch::start(const QString& query)
{
    clear();
    term = query.trimmed();
    next();
}

void ThreadSearch::clear()
{
    ++generation;
    term.clear();
    cursor.clear();
    rootMessage.clear();
    cursorTime = 0;
    matches.clear();
    selected = -1;
    pending = exhausted = error = false;
    emit changed();
}

bool ThreadSearch::canNext() const
{
    return started() && !pending && (selected + 1 < matches.size() || !exhausted);
}

void ThreadSearch::select(int index)
{
    selected = index;
    emit changed();
    emit matchSelected(matches.at(selected));
}

void ThreadSearch::previous()
{
    if (canPrevious())
        select(selected - 1);
}

void ThreadSearch::next()
{
    if (!canNext())
        return;
    if (selected + 1 < matches.size()) {
        select(selected + 1);
        return;
    }
    error = false;
    pending = true;
    emit changed();
    loadNextPage();
}

void ThreadSearch::loadNextPage()
{
    constexpr int PageSize = 50;
    if (!channel || !repository.online()) {
        pending = false;
        error = true;
        emit changed();
        return;
    }

    const QPointer<ThreadSearch> guard(this);
    const auto request = generation;
    repository.loadThreadSearchPage(*channel, root, cursor, cursorTime, PageSize,
        [guard, request](const PostRepository::ThreadSearchPage& page) {
            if (!guard || guard->generation != request)
                return;
            auto& search = *guard;
            const auto matches = [&search](const QString& message) {
                return QuotedReplyFormat::stripFallback(message).contains(search.term, Qt::CaseInsensitive);
            };
            if (page.success) {
                if (search.cursor.isEmpty())
                    search.rootMessage = page.messages.value(search.root);
                const auto before = search.cursor;
                const auto beforeTime = search.cursorTime;
                for (auto it = page.postIds.crbegin(); it != page.postIds.crend(); ++it) {
                    const auto time = page.createAtById.value(*it);
                    if (!time || (!before.isEmpty()
                        && (time > beforeTime || (time == beforeTime && *it >= before))))
                        continue;
                    search.cursor = *it;
                    search.cursorTime = time;
                    if (matches(page.messages.value(*it)))
                        search.matches.append(*it);
                }
                if (search.cursor == before && (page.hasMore || !page.postIds.isEmpty())) {
                    search.error = true;
                } else if (!page.hasMore) {
                    search.exhausted = true;
                    if (matches(search.rootMessage))
                        search.matches.append(search.root);
                }
            } else {
                search.error = true;
            }

            const int next = search.selected + 1;
            if (next < search.matches.size()) {
                search.pending = false;
                search.select(next);
            } else if (search.error || search.exhausted) {
                search.pending = false;
                emit search.changed();
            } else {
                QTimer::singleShot(0, &search, [guard, request] {
                    if (guard && guard->generation == request)
                        guard->loadNextPage();
                });
            }
        });
}

} // namespace Mattermost
