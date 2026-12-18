#pragma once
#include <algorithm>

namespace transfer_policy {
inline constexpr int defaultConnections=64,minConnections=8,maxConnections=512;
inline constexpr int defaultActive=3,maxActive=12;
inline constexpr int defaultDiskThreads=2;
inline constexpr int defaultCacheMiB=32,minCacheMiB=8,maxCacheMiB=128;
constexpr int cache(int mib){ return std::clamp(mib,minCacheMiB,maxCacheMiB); }
constexpr int connections(int count){ return std::clamp(count,minConnections,maxConnections); }
constexpr int active(int count){ return std::clamp(count,1,maxActive); }
constexpr int disk(int threads){ return threads==2||threads==4?threads:1; }
}
