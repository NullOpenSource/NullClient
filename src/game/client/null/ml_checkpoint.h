#ifndef GAME_CLIENT_NULL_ML_CHECKPOINT_H
#define GAME_CLIENT_NULL_ML_CHECKPOINT_H
#include "ml_policy.h"
#include <base/vmath.h>
#include <locale>
#include <sstream>
#include <string>

struct CNullMlTask
{
 float m_Seconds = 10;
 int m_Clones = 1, m_GoalReward = 50, m_DeathPenalty = 25, m_FreezePenalty = 8;
 vec2 m_Start = vec2(0, 0), m_Goal = vec2(0, 0);
 bool m_HasStart = false, m_HasGoal = false, m_HasMap = false;
 unsigned m_MapCrc = 0;
 int m_Episodes = 0, m_Successes = 0;
 static void Write(std::ostream &O, const CNullMlTask &T) {
  O << T.m_Seconds << ' ' << T.m_Clones << ' ' << T.m_GoalReward << ' ' << T.m_DeathPenalty << ' ' << T.m_FreezePenalty << '\n';
  O << T.m_HasMap << ' ' << T.m_MapCrc << ' ' << T.m_HasStart << ' ' << T.m_HasGoal << ' ' << T.m_Start.x << ' ' << T.m_Start.y << ' ' << T.m_Goal.x << ' ' << T.m_Goal.y << ' ' << T.m_Episodes << ' ' << T.m_Successes << '\n';
 }
 static bool Read(std::istream &I, CNullMlTask &T, bool Metadata = true) {
  if(!(I >> T.m_Seconds >> T.m_Clones >> T.m_GoalReward >> T.m_DeathPenalty >> T.m_FreezePenalty)) return false;
  if(!std::isfinite(T.m_Seconds) || T.m_Seconds < 1 || T.m_Seconds > 120 || T.m_Clones < 1 || T.m_Clones > 128 || T.m_GoalReward < 25 || T.m_GoalReward > 200 || T.m_DeathPenalty < 1 || T.m_DeathPenalty > 100 || T.m_FreezePenalty < 1 || T.m_FreezePenalty > 50) return false;
  if(Metadata && !(I >> T.m_HasMap >> T.m_MapCrc >> T.m_HasStart >> T.m_HasGoal >> T.m_Start.x >> T.m_Start.y >> T.m_Goal.x >> T.m_Goal.y >> T.m_Episodes >> T.m_Successes)) return false;
  for(float V : {T.m_Start.x, T.m_Start.y, T.m_Goal.x, T.m_Goal.y}) if(!std::isfinite(V) || std::abs(V) > 10000000) return false;
  return T.m_Episodes >= 0 && T.m_Successes >= 0 && (!T.m_HasStart && !T.m_HasGoal || T.m_HasMap || !Metadata);
 }
};
struct CNullMlCheckpoint : CNullMlTask
{
 CNullMlPolicy m_Policy, m_Best;
 std::vector<CNullMlTask> m_Tasks;
 int m_Speed = 1, m_Updates = 0;
 bool m_HasBest = false;
 float m_BestScore = -1000000, m_BestReturn = -1000000;
 uint64_t m_Suite = 0;
 template<typename T> static void WriteArray(std::ostream &O, const T &A) { for(float W : A) O << W << ' '; O << '\n'; }
 template<typename T> static bool ReadArray(std::istream &I, T &A, float Bound = 100, bool Positive = false) {
  for(auto &W : A) if(!(I >> W) || !std::isfinite(W) || std::abs(W) > Bound || (Positive && W < 0)) return false;
  return true;
 }
 static void WritePolicy(std::ostream &O, const CNullMlPolicy &P) {
  O << P.m_Random << ' ' << P.m_AdamStep << '\n';
  WriteArray(O, P.m_First); WriteArray(O, P.m_Second); WriteArray(O, P.m_Critic); WriteArray(O, P.m_Moment); WriteArray(O, P.m_Variance);
 }
 static bool ReadPolicy(std::istream &I, CNullMlPolicy &P, int OldInputs = CNullMlPolicy::INPUTS) {
  if(!(I >> P.m_Random >> P.m_AdamStep) || !P.m_Random || P.m_AdamStep > 1000000000) return false;
  if(OldInputs != CNullMlPolicy::INPUTS) {
   const int OldFirst = (OldInputs+1)*CNullMlPolicy::HIDDEN, OldParameters = OldFirst+CNullMlPolicy::SECOND+CNullMlPolicy::HIDDEN+1;
   std::vector<float> First(OldFirst), Moment(OldParameters), Variance(OldParameters);
   if(!ReadArray(I,First) || !ReadArray(I,P.m_Second) || !ReadArray(I,P.m_Critic) || !ReadArray(I,Moment,1000) || !ReadArray(I,Variance,1000000,true)) return false;
   P.m_First.fill(0); P.m_Moment.fill(0); P.m_Variance.fill(0);
   for(int j = 0; j < CNullMlPolicy::HIDDEN; ++j) for(int i = 0; i <= OldInputs; ++i) {
    const int From = j*(OldInputs+1)+i, To = j*(CNullMlPolicy::INPUTS+1)+(i == OldInputs ? CNullMlPolicy::INPUTS : i);
    P.m_First[To] = First[From]; P.m_Moment[To] = Moment[From]; P.m_Variance[To] = Variance[From];
   }
   for(int i = OldFirst; i < OldParameters; ++i) {
    const int To = CNullMlPolicy::FIRST+i-OldFirst;
    P.m_Moment[To] = Moment[i]; P.m_Variance[To] = Variance[i];
   }
   return true;
  }
  return ReadArray(I, P.m_First) && ReadArray(I, P.m_Second) && ReadArray(I, P.m_Critic) && ReadArray(I, P.m_Moment, 1000) && ReadArray(I, P.m_Variance, 1000000, true);
 }
 std::string Encode() const {
  std::ostringstream O; O.imbue(std::locale::classic()); O.precision(9);
  O << "NULLML7\n" << m_Speed << ' ' << m_Updates << ' ' << m_HasBest << ' ' << m_BestScore << ' ' << m_BestReturn << ' ' << m_Suite << '\n';
  WritePolicy(O, m_Policy); if(m_HasBest) WritePolicy(O, m_Best);
  O << m_Tasks.size() << '\n';
  for(const auto &T : m_Tasks) CNullMlTask::Write(O, T);
  return O.str();
 }
 static bool Decode(const std::string &Data, CNullMlCheckpoint &Result) {
  if(Data.empty() || Data.size() > 2000000) return false;
  CNullMlCheckpoint N; std::istringstream I(Data); I.imbue(std::locale::classic()); std::string Magic;
  if(!(I >> Magic)) return false;
  if(Magic == "NULLML5" || Magic == "NULLML6" || Magic == "NULLML7") {
   const int OldInputs = Magic == "NULLML5" ? 96 : Magic == "NULLML6" ? 128 : CNullMlPolicy::INPUTS;
   if(!(I >> N.m_Speed >> N.m_Updates >> N.m_HasBest >> N.m_BestScore >> N.m_BestReturn >> N.m_Suite) || N.m_Speed < 1 || N.m_Speed > 100 || N.m_Updates < 0 || !std::isfinite(N.m_BestScore) || !std::isfinite(N.m_BestReturn) || (N.m_HasBest && (N.m_BestScore < 0 || N.m_BestScore > 1000)) || !ReadPolicy(I, N.m_Policy, OldInputs) || (N.m_HasBest && !ReadPolicy(I, N.m_Best, OldInputs))) return false;
   if(Magic != "NULLML7") N.m_Suite = 0;
   int Count; if(!(I >> Count) || Count < 0 || Count > 64) return false;
   N.m_Tasks.resize(Count); for(auto &T : N.m_Tasks) if(!CNullMlTask::Read(I, T)) return false;
   if(Count) static_cast<CNullMlTask &>(N) = N.m_Tasks.front();
  } else if(Magic == "NULLML3" || Magic == "NULLML4") {
   if(!CNullMlTask::Read(I, N, Magic == "NULLML4")) return false;
   if(Magic == "NULLML4" && (!(I >> N.m_Policy.m_Random) || !N.m_Policy.m_Random)) return false;
   std::array<float, 41 * CNullMlPolicy::HIDDEN> Old;
   std::array<float, 25 * 192> OldActor;
   if(!ReadArray(I, Old) || !ReadArray(I, OldActor)) return false;
   N.m_Policy.m_Second.fill(0);
   for(int A = 0; A < 192; ++A) for(int j = 0; j < 25; ++j) {
    const float W = OldActor[A*25+j];
    N.m_Policy.m_Second[(A/64)*25+j] += W/64;
    N.m_Policy.m_Second[(3+(A/32)%2)*25+j] += W/96;
    N.m_Policy.m_Second[(5+(A/16)%2)*25+j] += W/96;
    if(A/16%2) for(int k = 0; k < CNullMlPolicy::AIMS/16; ++k) N.m_Policy.m_Second[(7+(A%16)*(CNullMlPolicy::AIMS/16)+k)*25+j] += W/6;
   }
   N.m_Policy.m_First.fill(0);
   for(int j = 0; j < CNullMlPolicy::HIDDEN; ++j) {
    for(int i = 0; i < 40; ++i) N.m_Policy.m_First[j * (CNullMlPolicy::INPUTS+1) + (i < 8 ? i : i + 8)] = Old[j * 41 + i];
    N.m_Policy.m_First[j * (CNullMlPolicy::INPUTS+1) + CNullMlPolicy::INPUTS] = Old[j * 41 + 40];
   }
   N.m_Tasks.push_back(N);
  } else return false;
  I >> std::ws; if(!I.eof()) return false;
  Result = std::move(N); return true;
 }
};
#endif
