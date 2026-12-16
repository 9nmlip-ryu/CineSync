// Match only local evidence. Titles alone can never trigger automatic opening.
using uint32_t = unsigned int;
static_assert(sizeof(uint32_t)==4);
namespace {
enum Evidence : uint32_t {
    sameTitle=1, sameEpisode=2, episodeConflict=4, sameYear=8,
    yearConflict=16, sameSample=32, sameSize=64, sameDuration=128,
    durationConflict=256, confirmed=512, missingEpisode=1024
};
int rank(uint32_t bits) noexcept {
    if (bits & confirmed) return 110;
    if (bits & (episodeConflict | yearConflict)) return 0;
    if ((bits & (sameSample | sameSize)) == (sameSample | sameSize))
        return (bits & durationConflict) ? 65 : 100;
    if (!(bits & sameTitle)) return 0;
    if (bits & (durationConflict | missingEpisode)) return 35;
    return 55 + ((bits & sameEpisode) ? 20 : 0) + ((bits & sameYear) ? 10 : 0)
              + ((bits & sameDuration) ? 10 : 0);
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
