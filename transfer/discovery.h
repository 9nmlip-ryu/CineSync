#pragma once
#include <chrono>

// Called with active (unpaused) time only. Lookup again once a cold DHT
// actually has contacts, even if the initial lookup ran before bootstrap.
struct Discovery {
    using Seconds = std::chrono::seconds;
    enum Action { None, Dht, All };
    Seconds next{30};
    int attempts=0;
    bool hadRoutes=false;

    Action poll(Seconds age, int routes, int connected) {
        if(age>=next) {
            ++attempts;
            hadRoutes=routes>0;
            next=age+Seconds(next==Seconds(30)?45:180);
            allowWarmLookup=age+Seconds(15);
            return All;
        }
        if(routes==0)hadRoutes=false;
        if(!hadRoutes && routes>0 && age>=Seconds(5)) {
            hadRoutes=true;
            if(!connected && age>=allowWarmLookup && age+Seconds(5)<next) {
                ++attempts;
                allowWarmLookup=age+Seconds(30);
                return Dht;
            }
        }
        return None;
    }
private:
    Seconds allowWarmLookup{};
};
