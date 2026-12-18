// Only a unique identical file or two consistent local audio matches may open it.
// A shared title, identifier or a score sent by another peer never suffices.
using uint32_t = unsigned int;
static_assert(sizeof(uint32_t)==4);
namespace {
enum Evidence : uint32_t {
    sameTitle=1, sameEpisode=2, episodeConflict=4, sameYear=8,
    yearConflict=16, sameSample=32, sameSize=64, sameDuration=128,
    durationConflict=256, confirmed=512, missingEpisode=1024, sameWork=2048, nearYear=4096, idConflict=8192
};
int rank(uint32_t bits) noexcept {
    if (bits & (episodeConflict | yearConflict | idConflict)) return 0;
    if ((bits & (sameSample | sameSize)) == (sameSample | sameSize))
        return (bits & durationConflict) ? 65 : 100;
    if (!(bits & (sameTitle | sameWork))) return 0;
    if (bits & (durationConflict | missingEpisode)) return 35;
    if (bits & confirmed) return 110;
    const int score=55 + ((bits & sameEpisode) ? 20 : 0) + ((bits & sameYear) ? 10 : 0)
              + ((bits & sameDuration) ? 10 : 0) + ((bits & sameWork) ? 5 : 0)
              + ((bits & nearYear) ? 5 : 0);
    return score>95 ? 95 : score;
}
}
extern "C"
#ifdef _WIN32
__declspec(dllexport)
#endif
int cs_match(const uint32_t* evidence, int count, int* scores) noexcept {
    int best = -1, maxScore = 0;
    for (int i=0; i<count; ++i) {
        const int s = scores[i] = rank(evidence[i]);
        if (s > maxScore) { best = i; maxScore = s; }
        else if (s == maxScore) best = -1;
    }
    return maxScore >= 100 ? best : -1;
}
