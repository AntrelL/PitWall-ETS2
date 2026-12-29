#pragma once
// Several drivers on one track. Each program times its own driver and tells the others only its public record:
//   {"name","team","teamColor","color","vehicle","live","car":[t,x,z,h,v],"track":{"id","name"},
//    "run":{"state":"none|waiting|running|finished|dnf","circuit","gates","lap","laps","elapsed","total","best","stops","pit","passes":[[lap,gate,t],...]}}
#include "run.h"

namespace pitwall {
std::string trackPrint(const Track& t);          // the same for two computers with the same lines, whatever the track is called
// Keeps only the fields above, with sane values: records come from other people. Throws when it is not a record at all.
Json checkedPublic(const Json& record);
// Places on the track "print", one answer for each record in the same order:
//   {"place": from 1, 0 = not in this race, "gap", "interval": seconds to the leader and to the car ahead or null, "laps": whole laps behind the leader}
// The clocks compared are those of the runs, so the drivers need not have started at the same moment.
Json standings(const std::vector<Json>& records, const std::string& print);
}
