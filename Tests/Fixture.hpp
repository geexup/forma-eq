#pragma once
#include "Room.hpp"
// Synthetic response only. No listener data is embedded in the binary or tests.
inline void fixture(Room &r) {
    for (auto &pass : r.passes) {
        for (int j = 0; j < bandsN; j++) {
            double f = fc(j);
            pass.band[j] = {bellGain({83, 1.55, 9}, f) + bellGain({158, 2, 7}, f) + bellGain({490, 2, 3}, f) +
                                bellGain({2000, 1.4, -1.2}, f) + .6 * sin(log(f) * 7),
                            38};
        }
    }
    if (!r.prepare())
        std::abort();
}
