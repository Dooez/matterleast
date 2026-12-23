// SPDX-License-Identifier: MIT
#pragma once
#include "ChannelPostSource.h"
#include "backend/PostRepository.h"
#include "backend/types/BackendChannel.h"
#include "backend/types/BackendPost.h"
#include "options/MLOptions.h"
#include <QJsonArray>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <utility>

namespace Mattermost {

// Display coordinates are dense. Only the wrapped mixed source owns cursors.
class LatestResponsePostSource final : public AbstractPostSource {
    struct Entry {
        quint64 activity = 0;
        quint64 created = 0;
        QString witness;
    };
    ChannelPostSource& raw;
    PostRepository& repository;
    BackendChannel& channel;
    QHash<QString, Entry> entries;
    QStringList rows;
    QHash<QString, int> positions;
    QSet<QString> dirty, loading, queued;
    struct Demand {
        int first, last;
        QSet<QString> missing;
    };
    QVector<Demand> requests;
    static constexpr int MixedPageSize = 100;
    static constexpr int StarterTarget = 30;
    std::function<bool(const BackendPost&)> visible;
    QString pageCursor;
    QSet<QString> readyStarters, missingStarters;
    QTimer reorder, save;
    QString oldest;
    int pendingFirst = -1, pendingLast = -1;
    bool validated = false;

    bool less(const QString& a, const QString& b) const {
        const auto x = entries.value(a);
        const auto y = entries.value(b);
        if (x.activity != y.activity)
            return x.activity < y.activity;
        if (x.created != y.created)
            return x.created < y.created;
        return a < b;
    }
    void indexFrom(int first) {
        for (int i = first; i < rows.size(); ++i)
            positions[rows.at(i)] = i;
    }
    void publishInsertion(int first, int count) {
        indexFrom(first);
        emit itemsInserted(first, count);
        const int end = first + count;
        for (int i = first; i < end;) {
            if (!isAvailable(i)) {
                ++i;
                continue;
            }
            const int start = i++;
            while (i < end && isAvailable(i)) ++i;
            emit rangeAvailable(start, i - 1);
        }
    }
    void insert(const QString& id) {
        const int i = std::lower_bound(rows.cbegin(), rows.cend(), id,
                                       [this](const QString& a, const QString& b) { return less(a, b); }) -
                      rows.cbegin();
        rows.insert(i, id);
        publishInsertion(i, 1);
    }
    void flush(bool live = false) {
        if (!raw.recoveryRequested() || dirty.isEmpty() || reorder.isActive())
            return;
        if (dirty.size() == 1) {
            const auto id = *dirty.cbegin();
            const int i = positions.value(id, -1);
            if (i >= 0 && (i == 0 || !less(id, rows.at(i - 1))) &&
                (i + 1 == rows.size() || !less(rows.at(i + 1), id))) {
                dirty.clear();
                save.start();
                return;
            }
        }
        const auto old = rows;
        QStringList changed;
        for (const auto& id : std::as_const(dirty))
            if (entries.contains(id))
                changed.append(id);
        const auto cmp = [this](const QString& a, const QString& b) { return less(a, b); };
        std::sort(changed.begin(), changed.end(), cmp);
        rows.clear();
        for (const auto& id : old)
            if (!dirty.contains(id))
                rows.append(id);
        dirty.clear();
        const int split = rows.size();
        rows.append(changed);
        std::inplace_merge(rows.begin(), rows.begin() + split, rows.end(), cmp);
        int first = 0, last = rows.size() - 1;
        while (first <= last && old.at(first) == rows.at(first))
            ++first;
        while (last >= first && old.at(last) == rows.at(last))
            --last;
        if (first <= last) {
            indexFrom(first);
            if (live) {
                const int ms = std::clamp(MLOptions::instance()->value<int>(ReorderKey, 1000), 0, 60000);
                if (ms) reorder.start(ms);
            }
            mappingChanged(first, last);
        }
        save.start();
    }
    void trackStarter(const QString& id, const BackendPost* root) {
        if (!root)
            missingStarters.insert(id);
        else if (!visible || visible(*root))
            readyStarters.insert(id);
    }
    void ingest(int first, int last) {
        const int cursorIndex = pageCursor.isEmpty() ? -1 : raw.indexOfPost(pageCursor);
        const bool live = first == last && last == raw.itemCount() - 1 && validated;
        QStringList added;
        for (int i = last; i >= first; --i) {
            const auto* post = raw.postAt(i);
            if (!post)
                continue;
            const int edge = raw.indexOfPost(oldest);
            if ((edge < 0 || i < edge) && raw.isPostPositionAuthoritative(post->id))
                oldest = post->id;
            if (post->isDeleted && !post->root_id.isEmpty())
                continue;
            const auto id = post->root_id.isEmpty() ? post->id : post->root_id;
            const auto* root = channel.postIdToPost.value(id);
            const quint64 at = std::max<quint64>(post->create_at, root ? root->last_reply_at : 0);
            const bool fresh = !entries.contains(id);
            auto& e = entries[id];
            if (root)
                e.created = root->create_at;
            const bool changed = at > e.activity;
            if (at >= e.activity) {
                e.activity = at;
                if (raw.isPostPositionAuthoritative(post->id))
                    e.witness = post->id;
            }
            if (i == raw.itemCount() - 1 && raw.isPostPositionAuthoritative(post->id))
                validated = true;
            if (fresh) {
                added.append(id);
                // Only count roots discovered before this request's cursor.
                // Live appends and existing threads cannot satisfy older demand.
                if (i < cursorIndex && raw.isPostPositionAuthoritative(post->id))
                    trackStarter(id, root);
            } else if (changed) {
                dirty.insert(id);
            }
        }

        // Publish the usual history prepend as one edit. In particular, finish
        // choosing the mixed cursor before any synchronous viewport demand.
        if (!added.isEmpty()) {
            std::sort(added.begin(), added.end(),
                      [this](const QString& a, const QString& b) { return less(a, b); });
            const int count = added.size();
            // During a live cooldown, only the clean subsequence must
            // remain sorted. A history prepend need not wait for the timer.
            const auto clean = std::find_if(rows.cbegin(), rows.cend(),
                [this](const QString& id) { return !dirty.contains(id); });
            if (rows.isEmpty() || (clean != rows.cend() && less(added.last(), *clean))) {
                added.append(rows);
                rows.swap(added);
                publishInsertion(0, count);
            } else if (dirty.isEmpty()) {
                for (const auto& id : std::as_const(added))
                    insert(id);
            } else {
                const int start = rows.size();
                rows.append(added);
                for (const auto& id : std::as_const(added))
                    dirty.insert(id);
                publishInsertion(start, count);
            }
        }
        flush(live);
        if (validated && raw.recoveryRequested() && dirty.isEmpty())
            save.start();
    }
    void persist() {
        if (!validated || rows.isEmpty() || !dirty.isEmpty() || !raw.recoveryRequested())
            return;
        QJsonArray items;
        for (int i = std::max(0, int(rows.size()) - LatestResponseCacheWindowSize); i < rows.size(); ++i) {
            const auto& id = rows.at(i);
            items.append(QJsonArray{id, double(entries.value(id).activity)});
        }
        const auto edge = entries.value(rows.last()).activity;
        if (edge && edge == channel.last_post_at)
            repository.activityWindow(channel.id, {{"edge", double(edge)}, {"items", items}});
    }
    void finishLookup(const QString& id) {
        loading.remove(id);
        QVector<QPair<int, int>> completed;
        for (int i = requests.size() - 1; i >= 0; --i) {
            auto& request = requests[i];
            if (request.missing.remove(id) && request.missing.isEmpty()) {
                completed.append(qMakePair(request.first, request.last));
                requests.removeAt(i);
            }
        }
        for (const auto& range : std::as_const(completed))
            emit rangeRequestFinished(range.first, range.second);
    }
    void pump() {
        while (raw.recoveryRequested() && loading.size() < 4 && !queued.isEmpty()) {
            const QString id = *queued.cbegin();
            queued.remove(id);
            if (!entries.contains(id) || channel.postIdToPost.contains(id)) {
                finishLookup(id);
                continue;
            }
            loading.insert(id);
            QPointer<LatestResponsePostSource> guard(this);
            repository.loadPost(
                id,
                [guard, id](const PostRepository::PostResult& r) {
                    if (!guard)
                        return;
                    const auto done = [guard, id](const PostRepository::PostResult&) {
                        if (!guard)
                            return;
                        guard->finishLookup(id);
                        guard->pump();
                    };
                    if (!r.success && guard->raw.recoveryRequested() && guard->validated &&
                        guard->repository.online())
                        guard->repository.loadPost(id, done);
                    else
                        done(r);
                },
                true);
        }
    }

  public:
    LatestResponsePostSource(ChannelPostSource& source, PostRepository& repo, BackendChannel& c,
                             std::function<bool(const BackendPost&)> predicate = {})
        : raw(source), repository(repo), channel(c), visible(std::move(predicate)) {
        reorder.setSingleShot(true);
        save.setSingleShot(true);
        save.setInterval(150);
        connect(&save, &QTimer::timeout, this, &LatestResponsePostSource::persist);
        connect(&reorder, &QTimer::timeout, this, [this] { flush(true); });
        connect(&source, &ChannelPostSource::windowConfirmed, this, &LatestResponsePostSource::ingest);
        connect(&raw, &AbstractPostSource::rangeAvailable, this, &LatestResponsePostSource::ingest);
        connect(&raw, &AbstractPostSource::recoveryDemandChanged, this, [this](bool active) {
            if (active) {
                const int tail = raw.itemCount() - 1;
                if (tail >= 0 && !raw.postIdAt(tail).isEmpty() && !raw.isAvailable(tail))
                    raw.requestRange(tail, tail, RequestReason::Initial, 0);
                flush();
                pump();
            } else
                reorder.stop();
        });
        connect(&raw, &AbstractPostSource::itemsRemoved, this, [this](int first, int) {
            if (!oldest.isEmpty() && raw.indexOfPost(oldest) < 0)
                oldest = raw.postIdAt(first);
        });
        connect(&raw, &AbstractPostSource::rangeRequestFinished, this, [this](int a, int b) {
            if (a != pendingFirst || b != pendingLast || pendingFirst < 0)
                return;
            pendingFirst = pendingLast = -1;
            // A short page or prefix repair can advance by less than the
            // requested span. Compare cursor identities, not estimated slots.
            const int next = raw.indexOfPost(oldest);
            if (next > 0 && next < raw.indexOfPost(pageCursor) &&
                readyStarters.size() < StarterTarget && raw.recoveryRequested()) {
                QTimer::singleShot(0, this, [this] {
                    if (raw.recoveryRequested() && raw.indexOfPost(oldest) > 0 &&
                        readyStarters.size() < StarterTarget)
                        fetchEarlier(RequestReason::Scroll);
                    else
                        finishEarlier();
                });
                return;
            }
            finishEarlier();
        });
        connect(&raw, &AbstractPostSource::bodyAvailabilityChanged, this,
                [this](int first, int last, bool present) {
                    if (present)
                        ingest(first, last);
                });
        connect(&channel, &BackendChannel::onPostBodyAvailabilityChanged, this,
                [this](const QString& id, bool available) {
                    int i = indexOfPost(id);
                    if (i >= 0) {
                        if (available) {
                            const auto* post = postAt(i);
                            if (post)
                                entries[id].created = post->create_at;
                            if (missingStarters.remove(id))
                                trackStarter(id, post);
                        } else if (readyStarters.remove(id)) {
                            missingStarters.insert(id);
                        }
                        emit bodyAvailabilityChanged(i, i, available);
                    }
                });
        // A recovered reply time changes activity without adding a mixed-history row.
        connect(&channel, &BackendChannel::onThreadSummaryChanged, this, [this](BackendPost& root) {
            auto it = entries.find(root.id);
            if (it == entries.end() || root.isDeleted || root.last_reply_at <= it->activity)
                return;
            it->activity = root.last_reply_at;
            dirty.insert(root.id);
            flush(true);
        });
        connect(&channel, &BackendChannel::onPostDeleted, this, [this](const QString& id) {
            int i = indexOfPost(id);
            auto* p = channel.postIdToPost.value(id);
            if (i < 0) {
                if (!p || p->root_id.isEmpty() || !entries.contains(p->root_id))
                    return;
                auto& entry = entries[p->root_id];
                if (entry.activity != p->create_at)
                    return;
                entry.activity = entry.created;
                entry.witness = p->root_id;
                for (const auto& replyId : channel.replyIds(p->root_id)) {
                    if (replyId == id)
                        continue;
                    const auto* reply = channel.postIdToPost.value(replyId);
                    if (reply && !reply->isDeleted && reply->create_at > entry.activity) {
                        entry.activity = reply->create_at;
                        entry.witness = reply->id;
                    }
                }
                dirty.insert(p->root_id);
                flush(true);
                return;
            }
            if (p && !p->isOwnPost())
                return;
            rows.removeAt(i);
            readyStarters.remove(id);
            missingStarters.remove(id);
            entries.remove(id);
            positions.remove(id);
            dirty.remove(id);
            indexFrom(i);
            emit itemsRemoved(i, 1);
            save.start();
        });
        QPointer<LatestResponsePostSource> guard(this);
        repo.activityWindow(c.id, {}, [guard](QJsonObject data) {
            if (!guard || guard->validated || !guard->dirty.isEmpty() || !guard->channel.last_post_at ||
                data.value("edge").toVariant().toULongLong() != guard->channel.last_post_at)
                return;
            const auto items = data.value("items").toArray();
            if (items.size() > LatestResponseCacheWindowSize)
                return;
            for (const auto& item : items) {
                const auto pair = item.toArray();
                const auto id = pair.at(0).toString();
                if (pair.size() != 2 || !pair.at(1).isDouble() || pair.at(1).toDouble() <= 0 ||
                    pair.at(1).toDouble() > data.value("edge").toDouble() || id.isEmpty() ||
                    guard->entries.contains(id))
                    continue;
                guard->entries[id].activity = pair.at(1).toVariant().toULongLong();
                guard->insert(id);
            }
        });
    }
    AbstractPostSource* wrappedSource() const override { return &raw; }
    int itemCount() const override { return rows.size(); }
    QString postIdAt(int i) const override { return rows.value(i); }
    int indexOfPost(const QString& id) const override { return positions.value(id, -1); }
    BackendPost* postAt(int i) const override { return channel.postIdToPost.value(postIdAt(i)); }
    bool isAvailable(int i) const override { return postAt(i) != nullptr; }
    bool isPostPositionAuthoritative(const QString& id) const override {
        const auto witness = entries.value(id).witness;
        return !witness.isEmpty() && raw.isPostPositionAuthoritative(witness);
    }
    int ensurePostIndex(const QString& id) override {
        if (!positions.contains(id)) {
            int i = raw.ensurePostIndex(id);
            if (i >= 0)
                ingest(i, i);
        }
        return indexOfPost(id);
    }
    void requestRange(int a, int b, RequestReason, quint64) override {
        Demand demand{a, b, {}};
        for (int i = std::max(a, 0); i <= b && i < itemCount(); ++i) {
            if (isAvailable(i))
                continue;
            const auto& id = rows.at(i);
            demand.missing.insert(id);
            if (!loading.contains(id))
                queued.insert(id);
        }
        if (demand.missing.isEmpty()) {
            emit rangeRequestFinished(a, b);
            return;
        }
        requests.append(std::move(demand));
        pump();
    }
    bool canRequestBeforeFirst() const override {
        return pageCursor.isEmpty() && raw.recoveryRequested() && raw.indexOfPost(oldest) > 0;
    }
    void requestBeforeFirst(RequestReason reason, quint64) override {
        if (!canRequestBeforeFirst()) {
            emit beforeFirstRequestFinished();
            return;
        }
        fetchEarlier(reason);
    }

  private:
    void finishEarlier() {
        pageCursor.clear();
        readyStarters.clear();
        missingStarters.clear();
        emit beforeFirstRequestFinished();
    }
    void fetchEarlier(RequestReason reason) {
        pageCursor = oldest;
        pendingLast = raw.indexOfPost(oldest) - 1;
        pendingFirst = std::max(0, pendingLast - MixedPageSize + 1);
        raw.requestBeforeCursor(pendingLast + 1, MixedPageSize, reason);
    }
};
} // namespace Mattermost
