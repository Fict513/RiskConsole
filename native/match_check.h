#pragma once
#include "match.h"
#include <iosfwd>
void runSoak(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned batches,unsigned base);
void verifyMatches(const std::vector<Board>& boards, const GameRules& rules, std::ostream& log);
void verifyCampaign(const std::vector<Board>& boards, const GameRules& rules, std::ostream& log);
void runCampaignTrials(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned count,unsigned seed,int difficulty);
void runLeague(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned openings,unsigned start,int difficulty=1);
void runLadder(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned openings,unsigned start);
