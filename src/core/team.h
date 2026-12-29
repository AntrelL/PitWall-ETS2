#pragma once
// Teams and accounts, team.json:
//   "teams": [{"id", "name", "color", "pit": marker of the box, "key": shared by the team, seals what rivals must not read}]
//   "people": [{"id", "name", "role": "driver" or "engineer", "team", "color", "car"}], "self": the person who drives on this computer
//   "entries": [{"id", "at", "driver", "car", "kind", "sum", "note"}]
// A sum below zero is an expense. Names are stored as text, so an entry survives a renamed driver or a removed mod.
#include "track.h"

namespace pitwall {
Json checkedTeam(const Json& team);                                         // what may be stored; throws a Russian message
// {"all": {"income", "expense", "balance"}, "drivers": {name: balance}, "cars": {name: balance}, "kinds": {kind: balance}}
Json teamTotals(const Json& team);
}
