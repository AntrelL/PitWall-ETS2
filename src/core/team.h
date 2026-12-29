#pragma once
// Accounts of the team, team.json: {"entries": [{"id", "at", "driver", "car", "kind", "sum", "note"}]}.
// A sum below zero is an expense. Names are stored as text, so an entry survives a renamed driver or a removed mod.
#include "track.h"

namespace pitwall {
Json checkedTeam(const Json& team);                                         // what may be stored; throws a Russian message
// {"all": {"income", "expense", "balance"}, "drivers": {name: balance}, "cars": {name: balance}, "kinds": {kind: balance}}
Json teamTotals(const Json& team);
}
