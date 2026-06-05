#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <QHash>
#include <QSet>
#include <QPair>
#include <opencv2/core.hpp>
#include <cstdint>

namespace hpb {

/**
 * Identity store. Matches face embeddings to known people (cosine similarity),
 * creates new auto-ID users on first sighting, and persists everything under
 * %LOCALAPPDATA%/HPB/users (index.json + cropped profile JPGs).
 *
 * Privacy model (user-chosen): profile **photos auto-delete after 30 days**, but
 * **embeddings persist** so re-identification keeps working long-term.
 */
class UserBank : public QObject {
    Q_OBJECT
public:
    struct Sighting { QString photoPath; qint64 ts = 0; };
    struct User {
        int               id = 0;
        QString           name;
        QVector<cv::Mat>  embeddings;       // 128-D, L2-normalized
        QVector<float>    embeddingQuality; // parallel to embeddings: enrolment quality 0..1
        QVector<Sighting> sightings;
        QString           profilePhoto;     // path, may be empty after expiry
        qint64            firstSeen = 0;
        qint64            lastSeen  = 0;
    };

    explicit UserBank(QObject* parent = nullptr);
    ~UserBank() override;

    /// Reset per-session track→user associations (call when capture (re)starts).
    void beginSession();

    /// Match an embedding to a user with track-stickiness + quality-gated creation.
    /// Returns the user id, or -1 if the sighting was skipped (low quality, no match).
    int observe(int trackId, const cv::Mat& embedding, const cv::Mat& alignedCrop,
                qint64 nowMs, float quality);

    QVector<User> users() const { return m_users; }
    User userById(int userId) const;
    int  userCount() const { return m_users.size(); }
    QString nameFor(int userId) const;

    void renameUser(int userId, const QString& name);
    void removeUser(int userId);
    void deletePhoto(int userId, const QString& photoPath);
    void clearAll();

    void sweepExpired(qint64 nowMs);   // delete photos older than 30 days
    QString dataDir() const { return m_dir; }

signals:
    void changed();

private:
    void load();
    void scheduleSave();
    void saveNow();
    int  indexOf(int userId) const;
    void bestMatch(const cv::Mat& emb, int& bestIdx, float& bestSim, int excludeIdx = -1) const;
    float scoreFor(int userIdx, const cv::Mat& emb) const;   // robust top-3-mean cosine
    void addEmbedding(User& u, const cv::Mat& emb, float quality);
    void savePhoto(User& u, const cv::Mat& crop, qint64 nowMs, float quality);
    bool autoMerge();                     // merge near-duplicate users; true if any merged
    static QPair<int,int> exKey(int a, int b) { return a < b ? qMakePair(a,b) : qMakePair(b,a); }
    void addExclusive(int a, int b) { if (a != b) m_exclusive.insert(exKey(a,b)); }
    bool isExclusive(int a, int b) const { return m_exclusive.contains(exKey(a,b)); }

    QString     m_dir;
    QString     m_indexPath;
    QVector<User> m_users;
    int         m_nextId = 1;
    QHash<int, int>    m_trackUser;       // trackId -> userId (per session)
    QHash<int, int>    m_userTrack;       // userId -> last owning trackId
    QSet<QPair<int,int>> m_exclusive;     // user pairs proven different (co-present)
    QHash<int, qint64> m_lastPhotoMs;     // userId -> last photo save (throttle)
    QHash<int, double> m_bestQuality;     // userId -> best profile quality
    bool        m_savePending = false;

    static constexpr int   kMaxEmbeddings  = 32;
    static constexpr int   kMaxSightings   = 60;
    static constexpr qint64 kPhotoIntervalMs = 4000;
    static constexpr qint64 kExpiryMs        = 30LL * 24 * 3600 * 1000;

    // Re-ID thresholds (cosine on L2-normalized SFace embeddings). Baselined to
    // SFace's canonical operating point (~0.363) now that detections are
    // letterboxed (aspect-correct) and embeddings are discriminative. The earlier
    // sub-0.30 values were a band-aid for the squashed-input embeddings and risked
    // merging different people.
    static constexpr float kSFaceCanonical = 0.363f; // SFace cosine same/different boundary
    static constexpr float kAssign = 0.36f;   // assign to existing user
    static constexpr float kKeep   = 0.30f;   // keep current sticky track user
    static constexpr float kSwitchMargin = 0.10f;
    static constexpr float kCreateQuality = 0.55f;   // spawn new user only on a clear face
    static constexpr float kEnrollQuality = 0.50f;   // add embedding/photo only on a good frame
    static constexpr float kMergeCentroid = 0.46f;   // auto-merge: centroid sim
    static constexpr float kMergePair     = 0.55f;   // auto-merge: avg of top-K cross pairs
    // Temporal continuity: a recently-seen best match is assigned at a lower bar
    // (the person who just left is almost certainly the one reappearing). Widened so a
    // person reappearing after a gap re-attaches instead of spawning a duplicate id.
    static constexpr float  kRecentAssign = 0.30f;
    static constexpr qint64 kRecentMs     = 15000;
    static constexpr float  kStrong       = 0.46f;   // assign even if co-present
    static constexpr qint64 kCoPresentMs  = 800;     // another track still live ⇒ co-present
};

} // namespace hpb
