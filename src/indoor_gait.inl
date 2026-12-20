// The action profile and the conversion from gait to metres/second are
// independent. Only redirect a slower, recognised local locomotion curve.
struct Bands {
    float low[4], high[4];
    bool valid() const {
        for (int i=0;i<4;i++) {
            if (!(low[i]>0.f && low[i]<=high[i] && high[i]<=20.f)) return false;
            if (i && (low[i]<low[i-1] || high[i]<high[i-1])) return false;
        }
        return true;
    }
    bool closeTo(const Bands& b) const {
        for (int i=0;i<4;i++) {
            if (!(std::fabs(low[i]-b.low[i])<=.002f && std::fabs(high[i]-b.high[i])<=.002f)) return false;
        }
        return true;
    }
};
struct BandState {
    bool active=false;
    Bands previous{}, applied{};
    bool apply(Bands& current, const Bands& local, const Bands& outdoor) {
        if (active && !current.closeTo(applied)) active=false; // the game rebuilt it
        if (!local.valid() || !outdoor.valid() || !current.valid() ||
            !(outdoor.high[3] > local.high[3]+.01f)) return false;
        if (!active && !current.closeTo(local)) return false;
        if (current.closeTo(outdoor)) return false;
        previous=local;
        applied=outdoor;
        current=outdoor;
        active=true;
        return true;
    }
    bool restore(Bands& current, const Bands& local) {
        const bool ours=active && current.closeTo(applied);
        active=false;
        if (!ours || !previous.closeTo(local)) return false;
        current=previous;
        return true;
    }
};
