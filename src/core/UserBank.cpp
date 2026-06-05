#include "core/UserBank.h"
#include "core/FaceRecognizer.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QByteArray>
#include <QTimer>

#include <array>
#include <algorithm>

namespace hpb {

namespace {

QByteArray embToB64(const cv::Mat& e)
{
    cv::Mat f = e.isContinuous() ? e : e.clone();
    return QByteArray(reinterpret_cast<const char*>(f.ptr<float>(0)),
                      int(f.total() * sizeof(float))).toBase64();
}

cv::Mat b64ToEmb(const QByteArray& b64)
{
    const QByteArray raw = QByteArray::fromBase64(b64);
    const int n = int(raw.size() / sizeof(float));
    if (n <= 0)
        return {};
    cv::Mat e(1, n, CV_32F);
    std::memcpy(e.ptr<float>(0), raw.constData(), raw.size());
    return e;
}

double sharpness(const cv::Mat& bgr)
{
    cv::Mat g, lap;
    cv::cvtColor(bgr, g, cv::COLOR_BGR2GRAY);
    cv::Laplacian(g, lap, CV_64F);
    cv::Scalar mu, sigma;
    cv::meanStdDev(lap, mu, sigma);
    return sigma[0] * sigma[0];
}

} // namespace

UserBank::UserBank(QObject* parent)
    : QObject(parent)
{
    m_dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
            + QStringLiteral("/users");
    QDir().mkpath(m_dir);
    m_indexPath = m_dir + QStringLiteral("/index.json");
    load();

    // Consolidate accidental duplicates off the hot path (avoids GUI stalls under
    // crowds where autoMerge per-sighting would be O(users²·embeddings²)).
    auto* mergeTimer = new QTimer(this);
    mergeTimer->setInterval(1000);
    connect(mergeTimer, &QTimer::timeout, this, [this] {
        if (autoMerge()) { saveNow(); emit changed(); }
    });
    mergeTimer->start();
}

UserBank::~UserBank()
{
    if (m_savePending)
        saveNow();
}

QString UserBank::nameFor(int userId) const
{
    for (const User& u : m_users)
        if (u.id == userId)
            return u.name;
    return QString();
}

UserBank::User UserBank::userById(int userId) const
{
    for (const User& u : m_users)
        if (u.id == userId)
            return u;
    return {};
}

void UserBank::deletePhoto(int userId, const QString& photoPath)
{
    const int i = indexOf(userId);
    if (i < 0) return;
    User& u = m_users[i];
    for (int s = 0; s < u.sightings.size(); ++s) {
        if (u.sightings[s].photoPath == photoPath) {
            QFile::remove(photoPath);
            u.sightings.removeAt(s);
            break;
        }
    }
    if (u.profilePhoto == photoPath)
        u.profilePhoto = u.sightings.isEmpty() ? QString() : u.sightings.back().photoPath;
    saveNow();
    emit changed();
}

void UserBank::beginSession()
{
    m_trackUser.clear();
    m_userTrack.clear();
    // Clear co-presence exclusivity at each clip/session boundary. Exclusivity is
    // only trustworthy *within* one continuous scene; carrying it across sources
    // permanently bars legitimate later merges (a one-frame split would otherwise
    // forever block combining the same person). Fresh scene → fresh evidence.
    m_exclusive.clear();
}

int UserBank::indexOf(int userId) const
{
    for (int i = 0; i < m_users.size(); ++i)
        if (m_users[i].id == userId) return i;
    return -1;
}

float UserBank::scoreFor(int userIdx, const cv::Mat& emb) const
{
    if (userIdx < 0 || userIdx >= m_users.size())
        return -1.0f;
    const QVector<cv::Mat>& embs = m_users[userIdx].embeddings;
    const QVector<float>&   q    = m_users[userIdx].embeddingQuality;
    if (embs.isEmpty())
        return -1.0f;
    // Robust per-user score: keep the 3 best embeddings (ranked by a quality-boosted
    // cosine so high-quality enrolments win ties), then RETURN their plain mean cosine
    // so the result stays calibrated to SFace's canonical thresholds. A single lucky or
    // garbage embedding can't manufacture a match; several good ones beat a one-off.
    struct Cand { float ranked; float plain; };
    std::array<Cand, 3> top{Cand{-2.0f, -2.0f}, Cand{-2.0f, -2.0f}, Cand{-2.0f, -2.0f}};
    for (int i = 0; i < embs.size(); ++i) {
        const float s = FaceRecognizer::cosine(emb, embs[i]);
        const float w = 0.85f + 0.15f * std::clamp(q.value(i, 0.5f), 0.0f, 1.0f); // mild boost
        const Cand c{s * w, s};
        if (c.ranked > top[0].ranked) { top[2] = top[1]; top[1] = top[0]; top[0] = c; }
        else if (c.ranked > top[1].ranked) { top[2] = top[1]; top[1] = c; }
        else if (c.ranked > top[2].ranked) { top[2] = c; }
    }
    float sum = 0.0f; int n = 0;
    for (const Cand& c : top) if (c.plain > -2.0f) { sum += c.plain; ++n; }
    return n > 0 ? sum / n : -1.0f;
}

void UserBank::bestMatch(const cv::Mat& emb, int& bestIdx, float& bestSim, int excludeIdx) const
{
    bestIdx = -1; bestSim = -1.0f;
    for (int i = 0; i < m_users.size(); ++i) {
        if (i == excludeIdx) continue;
        const float score = scoreFor(i, emb);
        if (score > bestSim) { bestSim = score; bestIdx = i; }
    }
}

void UserBank::addEmbedding(User& u, const cv::Mat& emb, float quality)
{
    // Add only if it brings new information (not near-identical to an existing one).
    float maxSim = -1.0f;
    for (const cv::Mat& e : u.embeddings)
        maxSim = std::max(maxSim, FaceRecognizer::cosine(emb, e));
    if (maxSim > 0.92f)
        return;
    if (u.embeddings.size() >= kMaxEmbeddings) {
        // Evict the LOWEST-quality embedding (not FIFO) so the retained set stays
        // a diverse pool of the best examples we have ever seen of this person.
        int worst = 0;
        for (int i = 1; i < u.embeddingQuality.size(); ++i)
            if (u.embeddingQuality[i] < u.embeddingQuality[worst]) worst = i;
        if (quality <= u.embeddingQuality.value(worst, 0.0f))
            return;                                  // new one is worse than all kept → drop it
        u.embeddings.removeAt(worst);
        u.embeddingQuality.removeAt(worst);
    }
    u.embeddings.push_back(emb.clone());
    u.embeddingQuality.push_back(quality);
}

void UserBank::savePhoto(User& u, const cv::Mat& crop, qint64 nowMs, float quality)
{
    if (crop.empty() || nowMs - m_lastPhotoMs.value(u.id, 0) < kPhotoIntervalMs)
        return;
    m_lastPhotoMs[u.id] = nowMs;
    const QString udir = m_dir + QStringLiteral("/%1").arg(u.id);
    QDir().mkpath(udir);
    const QString path = udir + QStringLiteral("/%1.jpg").arg(nowMs);
    if (!cv::imwrite(path.toStdString(), crop))
        return;
    u.sightings.push_back({path, nowMs});
    while (u.sightings.size() > kMaxSightings) {
        QFile::remove(u.sightings.front().photoPath);
        u.sightings.pop_front();
    }
    // Avatar = best (quality × sharpness).
    const double q = quality * (1.0 + sharpness(crop) / 200.0);
    if (u.profilePhoto.isEmpty() || q >= m_bestQuality.value(u.id, 0.0)) {
        m_bestQuality[u.id] = q;
        u.profilePhoto = path;
    }
}

int UserBank::observe(int trackId, const cv::Mat& embedding, const cv::Mat& crop,
                      qint64 nowMs, float quality)
{
    if (embedding.empty())
        return -1;

    int bestIdx; float bestSim;
    bestMatch(embedding, bestIdx, bestSim);

    // Co-presence: if the best match is currently owned by a DIFFERENT, still-live
    // track, it's a different person on screen at the same time — never auto-merge.
    // All faces in one inference frame share the same nowMs, so equality means
    // the best match was just seen on a different track in THIS frame ⇒ a
    // different person physically co-present (not the same person reappearing).
    const int  bestUserId = bestIdx >= 0 ? m_users[bestIdx].id : -1;
    const bool coPresent  = bestIdx >= 0
        && m_userTrack.value(bestUserId, -1) != trackId
        && m_users[bestIdx].lastSeen == nowMs;

    int userIdx = -1;
    const int stickyUserId = m_trackUser.value(trackId, -1);
    const int stickyIdx = stickyUserId >= 0 ? indexOf(stickyUserId) : -1;

    if (stickyIdx >= 0) {
        // Track already has an identity: stay on it unless another user is clearly better.
        const float simU = scoreFor(stickyIdx, embedding);
        if (bestIdx >= 0 && bestIdx != stickyIdx &&
            bestSim >= kAssign && (bestSim - simU) > kSwitchMargin)
            userIdx = bestIdx;                 // strong evidence of mis-assignment
        else if (simU >= kKeep || bestIdx == stickyIdx)
            userIdx = stickyIdx;               // sticky
        else if (bestIdx >= 0 && bestSim >= kAssign)
            userIdx = bestIdx;
        else
            userIdx = stickyIdx;               // default: keep the track's identity
    } else if (bestIdx >= 0 && bestSim >= kStrong) {
        userIdx = bestIdx;                      // strong match — assign even if co-present
    } else if (bestIdx >= 0 && bestSim >= kAssign && !coPresent) {
        userIdx = bestIdx;                      // confident match to existing
    } else if (bestIdx >= 0 && bestSim >= kRecentAssign && !coPresent &&
               (nowMs - m_users[bestIdx].lastSeen) <= kRecentMs) {
        userIdx = bestIdx;                      // temporal continuity (just-seen person)
    } else if (quality >= kCreateQuality) {
        User u;                                 // new identity (only on good frames)
        u.id = m_nextId++;
        u.name = QStringLiteral("Person %1").arg(u.id, 4, 10, QChar('0'));
        u.firstSeen = u.lastSeen = nowMs;
        m_users.push_back(u);
        userIdx = m_users.size() - 1;
    } else {
        return -1;                              // low quality + no match → wait
    }

    User& user = m_users[userIdx];

    // Anyone else seen on a different track in THIS same frame is a different person.
    for (const User& o : m_users)
        if (o.id != user.id && m_userTrack.value(o.id, -1) != trackId
            && o.lastSeen == nowMs)
            addExclusive(user.id, o.id);

    user.lastSeen = nowMs;
    m_trackUser[trackId] = user.id;
    m_userTrack[user.id] = trackId;
    // Enrollment vs. matching are separate concerns: we happily *match/label* a
    // mediocre frame, but only *add* an embedding/photo to the gallery when the
    // frame is genuinely good — otherwise marginal embeddings pollute the user's
    // set and degrade all future matches. A brand-new user always keeps its
    // first (creation-gated) embedding so it can be matched at all.
    if (quality >= kEnrollQuality || user.embeddings.isEmpty()) {
        addEmbedding(user, embedding, quality);
        savePhoto(user, crop, nowMs, quality);
    }

    // NOTE: autoMerge() runs on a low-frequency timer (not here) — it is
    // O(users² · embeddings²) and would otherwise stall the GUI thread under
    // crowds (many sightings/sec).
    scheduleSave();
    emit changed();
    return user.id;
}

bool UserBank::autoMerge()
{
    // Quality-weighted centroid (best examples dominate the mean direction).
    auto centroid = [](const User& u) -> cv::Mat {
        if (u.embeddings.isEmpty()) return {};
        cv::Mat c = cv::Mat::zeros(u.embeddings.front().size(), CV_32F);
        for (int i = 0; i < u.embeddings.size(); ++i)
            c += u.embeddings[i] * (0.5f + 0.5f * u.embeddingQuality.value(i, 0.5f));
        cv::normalize(c, c);
        return c;
    };
    // Average-linkage over the top-K cross pairs — robust vs. a single lucky pair
    // that the old single-best-pair test would wrongly merge on.
    auto avgTopPairs = [](const User& a, const User& b) -> float {
        std::array<float, 3> top{-2.0f, -2.0f, -2.0f};
        for (const cv::Mat& ea : a.embeddings)
            for (const cv::Mat& eb : b.embeddings) {
                const float s = FaceRecognizer::cosine(ea, eb);
                if (s > top[0]) { top[2] = top[1]; top[1] = top[0]; top[0] = s; }
                else if (s > top[1]) { top[2] = top[1]; top[1] = s; }
                else if (s > top[2]) { top[2] = s; }
            }
        float sum = 0.0f; int n = 0;
        for (float v : top) if (v > -2.0f) { sum += v; ++n; }
        return n > 0 ? sum / n : -1.0f;
    };

    bool mergedAny = false;
    bool changed = true;
    while (changed) {                 // iterate to a stable clustering (transitive merges)
        changed = false;
        for (int i = 0; i < m_users.size() && !changed; ++i) {
            const cv::Mat ci = centroid(m_users[i]);
            if (ci.empty()) continue;
            for (int j = i + 1; j < m_users.size(); ++j) {
                if (m_users[j].embeddings.isEmpty()) continue;
                if (isExclusive(m_users[i].id, m_users[j].id))
                    continue;                         // proven different (co-present)
                const cv::Mat cj = centroid(m_users[j]);
                const float centroidSim = FaceRecognizer::cosine(ci, cj);
                const float pairSim     = avgTopPairs(m_users[i], m_users[j]);
                if (centroidSim >= kMergeCentroid || pairSim >= kMergePair) {
                    // Merge j into i (older id wins).
                    User& a = m_users[i];
                    User& b = m_users[j];
                    for (int k = 0; k < b.embeddings.size(); ++k)
                        addEmbedding(a, b.embeddings[k], b.embeddingQuality.value(k, 0.5f));
                    a.sightings += b.sightings;
                    while (a.sightings.size() > kMaxSightings) {
                        QFile::remove(a.sightings.front().photoPath);
                        a.sightings.pop_front();
                    }
                    if (a.profilePhoto.isEmpty()) a.profilePhoto = b.profilePhoto;
                    a.firstSeen = std::min(a.firstSeen, b.firstSeen);
                    a.lastSeen  = std::max(a.lastSeen, b.lastSeen);
                    const int oldId = b.id, newId = a.id;
                    for (auto it = m_trackUser.begin(); it != m_trackUser.end(); ++it)
                        if (it.value() == oldId) it.value() = newId;
                    m_userTrack.remove(oldId);
                    // Carry exclusivity forward so a merged identity stays distinct
                    // from anyone the old one was proven different from.
                    QSet<QPair<int,int>> remapped;
                    for (const auto& pr : m_exclusive) {
                        int x = pr.first == oldId ? newId : pr.first;
                        int y = pr.second == oldId ? newId : pr.second;
                        if (x != y) remapped.insert(exKey(x, y));
                    }
                    m_exclusive = remapped;
                    m_bestQuality.remove(oldId);
                    m_users.removeAt(j);
                    mergedAny = changed = true;
                    break;                            // restart outer scan after a merge
                }
            }
        }
    }
    return mergedAny;
}

void UserBank::renameUser(int userId, const QString& name)
{
    for (User& u : m_users) {
        if (u.id == userId) { u.name = name; saveNow(); emit changed(); return; }
    }
}

void UserBank::removeUser(int userId)
{
    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users[i].id == userId) {
            QDir(m_dir + QStringLiteral("/%1").arg(userId)).removeRecursively();
            m_users.removeAt(i);
            saveNow();
            emit changed();
            return;
        }
    }
}

void UserBank::clearAll()
{
    for (const User& u : m_users)
        QDir(m_dir + QStringLiteral("/%1").arg(u.id)).removeRecursively();
    m_users.clear();
    m_lastPhotoMs.clear();
    m_bestQuality.clear();
    m_trackUser.clear();
    m_userTrack.clear();
    m_exclusive.clear();
    saveNow();
    emit changed();
}

void UserBank::sweepExpired(qint64 nowMs)
{
    bool dirty = false;
    for (User& u : m_users) {
        for (int i = u.sightings.size() - 1; i >= 0; --i) {
            if (nowMs - u.sightings[i].ts > kExpiryMs) {
                QFile::remove(u.sightings[i].photoPath);
                if (u.profilePhoto == u.sightings[i].photoPath)
                    u.profilePhoto.clear();
                u.sightings.removeAt(i);
                dirty = true;
            }
        }
        if (u.profilePhoto.isEmpty() && !u.sightings.isEmpty())
            u.profilePhoto = u.sightings.back().photoPath;   // newest remaining
    }
    if (dirty) { saveNow(); emit changed(); }
}

void UserBank::scheduleSave()
{
    if (m_savePending)
        return;
    m_savePending = true;
    QTimer::singleShot(1500, this, [this] { saveNow(); });
}

void UserBank::saveNow()
{
    m_savePending = false;
    QJsonObject root;
    root[QStringLiteral("nextId")] = m_nextId;
    QJsonArray usersArr;
    for (const User& u : m_users) {
        QJsonObject o;
        o[QStringLiteral("id")] = u.id;
        o[QStringLiteral("name")] = u.name;
        o[QStringLiteral("firstSeen")] = double(u.firstSeen);
        o[QStringLiteral("lastSeen")] = double(u.lastSeen);
        o[QStringLiteral("profile")] = u.profilePhoto;
        QJsonArray emb;
        for (const cv::Mat& e : u.embeddings)
            emb.append(QString::fromLatin1(embToB64(e)));
        o[QStringLiteral("embeddings")] = emb;
        QJsonArray embq;
        for (float q : u.embeddingQuality)
            embq.append(double(q));
        o[QStringLiteral("embQuality")] = embq;
        QJsonArray sg;
        for (const Sighting& s : u.sightings) {
            QJsonObject so;
            so[QStringLiteral("photo")] = s.photoPath;
            so[QStringLiteral("ts")] = double(s.ts);
            sg.append(so);
        }
        o[QStringLiteral("sightings")] = sg;
        usersArr.append(o);
    }
    root[QStringLiteral("users")] = usersArr;

    QFile f(m_indexPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.close();
    }
}

void UserBank::load()
{
    QFile f(m_indexPath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    f.close();

    m_nextId = root.value(QStringLiteral("nextId")).toInt(1);
    m_users.clear();
    for (const QJsonValue& v : root.value(QStringLiteral("users")).toArray()) {
        const QJsonObject o = v.toObject();
        User u;
        u.id = o.value(QStringLiteral("id")).toInt();
        u.name = o.value(QStringLiteral("name")).toString();
        u.firstSeen = qint64(o.value(QStringLiteral("firstSeen")).toDouble());
        u.lastSeen = qint64(o.value(QStringLiteral("lastSeen")).toDouble());
        u.profilePhoto = o.value(QStringLiteral("profile")).toString();
        for (const QJsonValue& e : o.value(QStringLiteral("embeddings")).toArray()) {
            cv::Mat m = b64ToEmb(e.toString().toLatin1());
            if (!m.empty()) u.embeddings.push_back(m);
        }
        const QJsonArray embq = o.value(QStringLiteral("embQuality")).toArray();
        for (const QJsonValue& q : embq)
            u.embeddingQuality.push_back(float(q.toDouble(0.5)));
        // Back-compat / safety: keep the quality array exactly parallel to embeddings.
        while (u.embeddingQuality.size() < u.embeddings.size())
            u.embeddingQuality.push_back(0.5f);
        u.embeddingQuality.resize(u.embeddings.size());
        for (const QJsonValue& s : o.value(QStringLiteral("sightings")).toArray()) {
            const QJsonObject so = s.toObject();
            u.sightings.push_back({so.value(QStringLiteral("photo")).toString(),
                                   qint64(so.value(QStringLiteral("ts")).toDouble())});
        }
        if (u.id >= m_nextId) m_nextId = u.id + 1;
        m_users.push_back(u);
    }
}

} // namespace hpb
