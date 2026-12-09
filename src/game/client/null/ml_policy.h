#ifndef GAME_CLIENT_NULL_ML_POLICY_H
#define GAME_CLIENT_NULL_ML_POLICY_H
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>

// Native categorical actor-critic. Physics always advances at its original tick rate.
struct CNullMlPolicy
{
 static constexpr int INPUTS = 132, HIDDEN = 24, AIMS = 64, ACTIONS = 12 * AIMS, OUTPUTS = 7 + AIMS;
 static constexpr float HOOK_EXPLORATION = 0.1f; // At least 5% for either hook choice.
 static constexpr int FIRST = (INPUTS + 1) * HIDDEN, SECOND = (HIDDEN + 1) * OUTPUTS;
 static constexpr int PARAMETERS = FIRST + SECOND + HIDDEN + 1;
 using CObservation = std::array<float, INPUTS>;
 using CGradient = std::array<float, PARAMETERS>;
 enum class EUpdateResult { APPLIED, KL_LIMIT, INVALID };
 struct CStatistics {
  float m_Kl = 0, m_Entropy = 0, m_ClipFraction = 0, m_ValueError = 0, m_GradientNorm = 0;
  EUpdateResult m_Result = EUpdateResult::INVALID;
 };
 struct CSample {
  CObservation m_Observation{};
  int m_Action = 0;
  float m_Probability = 0, m_Value = 0, m_NextValue = 0, m_Reward = 0;
  float m_Discount = 1, m_TraceDiscount = 1, m_Advantage = 0, m_Return = 0;
  bool m_End = false;
  bool m_HookAllowed = true;
 };
 std::array<float, FIRST> m_First;
 std::array<float, SECOND> m_Second;
 std::array<float, HIDDEN + 1> m_Critic{};
 std::array<float, PARAMETERS> m_Moment{}, m_Variance{};
 uint32_t m_Random = 0x745913, m_AdamStep = 0;
 static uint32_t NextRandom(uint32_t &State) { State ^= State << 13; State ^= State >> 17; State ^= State << 5; return State; }
 uint32_t Random() { return NextRandom(m_Random); }
 explicit CNullMlPolicy(uint32_t Seed = 0x745913) {
  m_Random = Seed ? Seed : 1;
  for(auto &W : m_First) W = ((Random() % 2001) / 1000.0f - 1) * 0.08f;
  for(auto &W : m_Second) W = ((Random() % 2001) / 1000.0f - 1) * 0.02f;
 }
 void Hidden(const CObservation &X, std::array<float, HIDDEN> &H) const {
  for(int j = 0; j < HIDDEN; ++j) {
   float V = m_First[j * (INPUTS + 1) + INPUTS];
   for(int i = 0; i < INPUTS; ++i) V += X[i] * m_First[j * (INPUTS + 1) + i];
   H[j] = std::tanh(V);
  }
 }
 void Heads(const CObservation &X, std::array<float, HIDDEN> &H, std::array<float, OUTPUTS> &Q, bool *pSaturated = nullptr, bool HookAllowed = true, std::array<float,OUTPUTS> *pBase = nullptr) const {
  Hidden(X, H);
  for(int a = 0; a < OUTPUTS; ++a) {
   float V = m_Second[a * (HIDDEN + 1) + HIDDEN];
   for(int j = 0; j < HIDDEN; ++j) V += H[j] * m_Second[a * (HIDDEN + 1) + j];
   Q[a] = V;
  }
  for(const auto Range : {std::pair<int,int>(0,3), {3,5}, {5,7}, {7,OUTPUTS}}) {
   float Max = -1e30f, Sum = 0;
   for(int a = Range.first; a < Range.second; ++a) Max = std::max(Max, Q[a]);
   for(int a = Range.first; a < Range.second; ++a) {
    if(pSaturated) pSaturated[a] = Q[a]-Max < -20;
    Q[a] = std::exp(std::max(-20.0f, Q[a] - Max)); Sum += Q[a];
   }
   for(int a = Range.first; a < Range.second; ++a) Q[a] /= Sum;
  }
  if(pBase) *pBase = Q;
  if(HookAllowed) for(int a = 5; a < 7; ++a) Q[a] = (1-HOOK_EXPLORATION)*Q[a]+HOOK_EXPLORATION/2;
  else { Q[5] = 1; Q[6] = 0; }
 }
 static float Probability(const std::array<float, OUTPUTS> &Q, int Action) {
  const int D = Action / (4*AIMS), J = (Action / (2*AIMS)) % 2, K = (Action / AIMS) % 2, A = Action % AIMS;
  return !K && A ? 0 : Q[D] * Q[3+J] * Q[5+K] * (K ? Q[7+A] : 1);
 }
 void Forward(const CObservation &X, std::array<float, HIDDEN> &H, std::array<float, ACTIONS> &P) const {
  std::array<float, OUTPUTS> Q; Heads(X, H, Q);
  for(int a = 0; a < ACTIONS; ++a) P[a] = Probability(Q, a);
 }
 float Value(const std::array<float, HIDDEN> &H) const {
  float V = m_Critic[HIDDEN];
  for(int j = 0; j < HIDDEN; ++j) V += H[j] * m_Critic[j];
  return V;
 }
 float Value(const CObservation &X) const {
  std::array<float, HIDDEN> H; Hidden(X, H); return Value(H);
 }
 int Act(const CObservation &X, bool Deterministic, float *pProbability = nullptr, float *pValue = nullptr, uint32_t *pRandom = nullptr, bool HookAllowed = true) {
  std::array<float, HIDDEN> H; std::array<float, OUTPUTS> Q; Heads(X, H, Q, nullptr, HookAllowed);
  const auto Choose = [&](int First, int Last) {
   if(Deterministic) return (int)(std::max_element(Q.begin()+First, Q.begin()+Last) - Q.begin()) - First;
   double R = (NextRandom(pRandom ? *pRandom : m_Random) + 0.5) / 4294967296.0;
   for(int a = First; a < Last-1; ++a) { R -= Q[a]; if(R <= 0) return a-First; }
   return Last-First-1;
  };
  const int D = Choose(0,3), J = Choose(3,5), K = Choose(5,7), A = K ? Choose(7,OUTPUTS) : 0;
  const int Action = D*(4*AIMS) + J*(2*AIMS) + K*AIMS + A;
  if(pProbability) *pProbability = Probability(Q, Action);
  if(pValue) *pValue = Value(H);
  return Action;
 }
 int Sample(const CObservation &X) { return Act(X, false); }
 static void Advantages(std::vector<CSample> &Samples) {
  float Next = 0;
  for(auto it = Samples.rbegin(); it != Samples.rend(); ++it) {
   const float Delta = it->m_Reward + it->m_Discount * it->m_NextValue - it->m_Value;
   Next = Delta + (it->m_End ? 0 : it->m_TraceDiscount * Next);
   it->m_Advantage = Next; it->m_Return = Next + it->m_Value;
  }
 }
 static void Normalize(std::vector<CSample> &Samples) {
  if(Samples.size() < 2) return;
  double Mean = 0, Variance = 0;
  for(const auto &S : Samples) Mean += S.m_Advantage;
  Mean /= Samples.size();
  for(const auto &S : Samples) Variance += (S.m_Advantage - Mean) * (S.m_Advantage - Mean);
  const double Scale = std::sqrt(Variance / Samples.size() + 1e-8);
  for(auto &S : Samples) S.m_Advantage = (float)((S.m_Advantage - Mean) / Scale);
 }
 // Pure gradient calculation: independently testable before Adam or clipping.
 bool Gradient(const CSample *pSamples, int Count, CGradient &G, CStatistics &Stats) const {
  G.fill(0); Stats = {};
  if(!pSamples || Count <= 0 || Count > 64) return false;
  float Kl = 0;
  for(int n = 0; n < Count; ++n) {
   const auto &S = pSamples[n];
   if(S.m_Action < 0 || S.m_Action >= ACTIONS || (!(S.m_Action/AIMS%2) && S.m_Action%AIMS) || !std::isfinite(S.m_Probability) || S.m_Probability <= 0 || S.m_Probability > 1 || !std::isfinite(S.m_Return) || !std::isfinite(S.m_Advantage)) return false;
   for(float X : S.m_Observation) if(!std::isfinite(X)) return false;
   if(!S.m_HookAllowed && S.m_Action/AIMS%2) return false;
   std::array<float, HIDDEN> H, Back{}; std::array<float, OUTPUTS> Q, Base, LogitGrad{};
   std::array<bool,OUTPUTS> Saturated{}; Heads(S.m_Observation, H, Q, Saturated.data(), S.m_HookAllowed, &Base);
   const float Ratio = Probability(Q, S.m_Action) / S.m_Probability;
   Kl += Ratio - 1 - std::log(std::max(Ratio, 1e-20f));
   const bool Clipped = (S.m_Advantage > 0 && Ratio > 1.2f) || (S.m_Advantage < 0 && Ratio < 0.8f);
   Stats.m_ClipFraction += std::abs(Ratio-1) > 0.2f;
   const float Scale = Clipped ? 0 : S.m_Advantage * Ratio;
   const int Choices[] = {S.m_Action/(4*AIMS), 3+(S.m_Action/(2*AIMS))%2, 5+(S.m_Action/AIMS)%2, 7+S.m_Action%AIMS};
   int Head = 0;
   for(const auto Range : {std::pair<int,int>(0,3), {3,5}, {5,7}, {7,OUTPUTS}}) {
    float Entropy = 0, BaseEntropy = 0;
    for(int a = Range.first; a < Range.second; ++a) if(Q[a] > 0) { Entropy -= Q[a]*std::log(Q[a]); BaseEntropy -= Base[a]*std::log(Q[a]); }
    // Regularize semantic heads independently. Joint action entropy favors
    // hold (64 aim variants) over release (one canonical action).
    Stats.m_Entropy += Entropy;
    const float HeadScale = Head == 3 && !(S.m_Action/AIMS%2) ? 0 : Scale;
    float SaturatedGrad = 0;
    const int MaxIndex = (int)(std::max_element(Q.begin()+Range.first,Q.begin()+Range.second)-Q.begin());
    for(int a = Range.first; a < Range.second; ++a) {
     const float Mixture = Head == 2 ? 1-HOOK_EXPLORATION : 1;
     if(Head == 2 && !S.m_HookAllowed) LogitGrad[a] = 0;
     else {
      const float Likelihood = Mixture*Base[Choices[Head]]/Q[Choices[Head]];
      const float EntropyGrad = Mixture*Base[a]*(-std::log(Q[a])-BaseEntropy);
      LogitGrad[a] = HeadScale*Likelihood*((a == Choices[Head] ? 1.0f : 0.0f)-Base[a])+0.005f*EntropyGrad;
     }
     if(Saturated[a]) SaturatedGrad += LogitGrad[a];
    }
    for(int a = Range.first; a < Range.second; ++a) {
     // Differentiate the -20 relative-logit floor, including its moving max.
     const float Grad = Saturated[a] ? 0 : LogitGrad[a]+(a == MaxIndex ? SaturatedGrad : 0);
     for(int j = 0; j < HIDDEN; ++j) { Back[j] += Grad * m_Second[a*(HIDDEN+1)+j]; G[FIRST+a*(HIDDEN+1)+j] += Grad*H[j]; }
     G[FIRST+a*(HIDDEN+1)+HIDDEN] += Grad;
    }
    ++Head;
   }
   const float Error = S.m_Return - Value(H);
   Stats.m_ValueError += Error*Error;
   const float CriticGrad = 0.5f * std::clamp(Error, -10.0f, 10.0f);
   for(int j = 0; j < HIDDEN; ++j) { Back[j] += CriticGrad * m_Critic[j]; G[FIRST + SECOND + j] += CriticGrad * H[j]; }
   G[PARAMETERS - 1] += CriticGrad;
   for(int j = 0; j < HIDDEN; ++j) {
    const float Grad = Back[j] * (1 - H[j] * H[j]);
    for(int i = 0; i < INPUTS; ++i) G[j * (INPUTS + 1) + i] += Grad * S.m_Observation[i];
    G[j * (INPUTS + 1) + INPUTS] += Grad;
   }
  }
  Stats.m_Kl = Kl / Count; Stats.m_Entropy /= Count; Stats.m_ClipFraction /= Count; Stats.m_ValueError /= Count;
  if(!std::isfinite(Stats.m_Kl) || !std::isfinite(Stats.m_Entropy) || !std::isfinite(Stats.m_ValueError)) return false;
  double Norm = 0;
  for(auto &V : G) { V /= Count; if(!std::isfinite(V)) return false; Norm += (double)V * V; }
  Stats.m_GradientNorm = (float)std::sqrt(Norm);
  return std::isfinite(Stats.m_GradientNorm);
 }
 // PPO-clip ascent and transactional Adam. Rejected updates never change state.
 bool Update(const CSample *pSamples, int Count, float *pKl = nullptr, CStatistics *pStats = nullptr) {
  CGradient G; CStatistics Stats;
  const bool Valid = Gradient(pSamples, Count, G, Stats);
  if(pKl) *pKl = Stats.m_Kl;
  if(Valid && Stats.m_Kl > 0.03f) Stats.m_Result = EUpdateResult::KL_LIMIT;
  if(pStats) *pStats = Stats;
  if(!Valid || Stats.m_Result == EUpdateResult::KL_LIMIT || m_AdamStep >= 1000000000) return false;
  const float Clip = std::min(1.0f, 0.5f / (Stats.m_GradientNorm + 1e-8f));
  CNullMlPolicy Next = *this; ++Next.m_AdamStep;
  const float B1 = 1 - std::pow(0.9f, (float)Next.m_AdamStep), B2 = 1 - std::pow(0.999f, (float)Next.m_AdamStep);
  for(int i = 0; i < PARAMETERS; ++i) {
   const float Grad = G[i] * Clip;
   if(!std::isfinite(m_Moment[i]) || !std::isfinite(m_Variance[i]) || m_Variance[i] < 0) return false;
   Next.m_Moment[i] = 0.9f * m_Moment[i] + 0.1f * Grad;
   Next.m_Variance[i] = 0.999f * m_Variance[i] + 0.001f * Grad * Grad;
   float &W = i < FIRST ? Next.m_First[i] : (i < FIRST + SECOND ? Next.m_Second[i - FIRST] : Next.m_Critic[i - FIRST - SECOND]);
   const float NewWeight = W + 0.0003f * (Next.m_Moment[i] / B1) / (std::sqrt(Next.m_Variance[i] / B2) + 1e-5f);
   if(!std::isfinite(NewWeight)) return false;
   W = std::clamp(NewWeight, -50.0f, 50.0f);
  }
  *this = Next; Stats.m_Result = EUpdateResult::APPLIED; if(pStats) *pStats = Stats;
  return true;
 }
 void Learn(const CObservation &X, int Action, float Advantage) {
  if(Action < 0 || Action >= ACTIONS) return;
  CSample S; S.m_Observation = X; S.m_Action = Action; S.m_Advantage = Advantage; S.m_Return = Value(X);
  std::array<float, HIDDEN> H; std::array<float, ACTIONS> P; Forward(X, H, P); S.m_Probability = P[Action]; Update(&S, 1);
 }
};
#endif
