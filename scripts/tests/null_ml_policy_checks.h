// Independent double-precision objective. No production forward/entropy/gradient
// helpers are used here, so finite differences can catch backpropagation errors.
static double ReferenceObjective(const CNullMlPolicy &P, const CNullMlPolicy::CSample &S, double *pEntropy = nullptr)
{
 std::array<double,CNullMlPolicy::HIDDEN> H{};
 std::array<double,CNullMlPolicy::OUTPUTS> Q{};
 for(int j = 0; j < CNullMlPolicy::HIDDEN; ++j) {
  double V = P.m_First[j*(CNullMlPolicy::INPUTS+1)+CNullMlPolicy::INPUTS];
  for(int i = 0; i < CNullMlPolicy::INPUTS; ++i) V += (double)P.m_First[j*(CNullMlPolicy::INPUTS+1)+i]*S.m_Observation[i];
  H[j] = std::tanh(V);
 }
 for(int a = 0; a < CNullMlPolicy::OUTPUTS; ++a) {
  Q[a] = P.m_Second[a*(CNullMlPolicy::HIDDEN+1)+CNullMlPolicy::HIDDEN];
  for(int j = 0; j < CNullMlPolicy::HIDDEN; ++j) Q[a] += P.m_Second[a*(CNullMlPolicy::HIDDEN+1)+j]*H[j];
 }
 for(auto R : {std::pair<int,int>{0,3},{3,5},{5,7},{7,CNullMlPolicy::OUTPUTS}}) {
  double Sum = 0, Max = *std::max_element(Q.begin()+R.first,Q.begin()+R.second);
  for(int a = R.first; a < R.second; ++a) { Q[a] = std::exp(std::max(-20.0,Q[a]-Max)); Sum += Q[a]; }
  for(int a = R.first; a < R.second; ++a) Q[a] /= Sum;
 }
 Q[5] = 0.9*Q[5]+0.05; Q[6] = 0.9*Q[6]+0.05;
 if(!S.m_HookAllowed) { Q[5] = 1; Q[6] = 0; }
 double Entropy = 0, Selected = 0;
 for(double Probability : Q) if(Probability > 0) Entropy -= Probability*std::log(Probability);
 for(int D = 0; D < 3; ++D) for(int J = 0; J < 2; ++J) for(int K = 0; K < 2; ++K)
  for(int A = 0; A < (K ? CNullMlPolicy::AIMS : 1); ++A) {
   const double Probability = Q[D]*Q[3+J]*Q[5+K]*(K ? Q[7+A] : 1);
   if(D*4*CNullMlPolicy::AIMS+J*2*CNullMlPolicy::AIMS+K*CNullMlPolicy::AIMS+A == S.m_Action) Selected = Probability;
  }
 double Value = P.m_Critic[CNullMlPolicy::HIDDEN];
 for(int j = 0; j < CNullMlPolicy::HIDDEN; ++j) Value += P.m_Critic[j]*H[j];
 const double Error = S.m_Return-Value, Abs = std::abs(Error);
 const double Huber = Abs <= 10 ? Error*Error/2 : 10*(Abs-5);
 const double Ratio = Selected/S.m_Probability;
 if(pEntropy) *pEntropy = Entropy;
 return std::min(Ratio*S.m_Advantage,std::clamp(Ratio,0.8,1.2)*S.m_Advantage)+0.005*Entropy-0.5*Huber;
}
static float &PolicyParameter(CNullMlPolicy &P, int i)
{
 return i < P.FIRST ? P.m_First[i] : i < P.FIRST+P.SECOND ? P.m_Second[i-P.FIRST] : P.m_Critic[i-P.FIRST-P.SECOND];
}
static bool SamePolicy(const CNullMlPolicy &A, const CNullMlPolicy &B)
{
 return A.m_First == B.m_First && A.m_Second == B.m_Second && A.m_Critic == B.m_Critic && A.m_Moment == B.m_Moment && A.m_Variance == B.m_Variance && A.m_AdamStep == B.m_AdamStep && A.m_Random == B.m_Random;
}
static void PolicyMathFixture()
{
 auto Policy = std::make_unique<CNullMlPolicy>(713);
 auto &P = *Policy;
 for(int i = 0; i <= P.HIDDEN; ++i) P.m_Critic[i] = (i%5-2)*0.07f;
 CNullMlPolicy::CSample S;
 for(int i = 0; i < P.INPUTS; ++i) S.m_Observation[i] = std::sin(i*0.3f)*0.5f;
 double PeakError = 0;
 for(int Case = 0; Case < 9; ++Case) {
  if(Case == 6) P.m_Second[(7+13)*(P.HIDDEN+1)+P.HIDDEN] = -30;
  if(Case == 7) P.m_Second[(P.HIDDEN+1)+P.HIDDEN] = -30;
  S.m_HookAllowed = Case != 8;
  S.m_Action = Case%2 || Case == 8 ? 4*P.AIMS : 7*P.AIMS+13;
  std::array<float,P.HIDDEN> H; std::array<float,P.ACTIONS> Prob;
  if(S.m_HookAllowed) P.Forward(S.m_Observation,H,Prob);
  else { std::array<float,P.OUTPUTS> Q; P.Heads(S.m_Observation,H,Q,nullptr,false); for(int A = 0; A < P.ACTIONS; ++A) Prob[A] = P.Probability(Q,A); }
  S.m_Probability = Prob[S.m_Action]/(Case < 2 || Case == 8 ? 1 : Case < 4 ? 1.5f : 0.5f);
  S.m_Advantage = Case%2 ? -0.7f : 0.7f;
  S.m_Return = Case < 4 ? 0.3f : 20;
  CNullMlPolicy::CGradient Gradient; CNullMlPolicy::CStatistics Stats;
  Check(P.Gradient(&S,1,Gradient,Stats),"pure PPO gradient accepts finite canonical actions");
  double Entropy; ReferenceObjective(P,S,&Entropy);
  Check(std::abs(Entropy-Stats.m_Entropy) < 1e-5,"semantic head entropy equals independent reference without hook cardinality bonus");
  for(int i = 0; i < P.PARAMETERS; ++i) {
   float &W = PolicyParameter(P,i); const float Original = W;
   W = Original+0.002f; const double Up = ReferenceObjective(P,S); const float Upper = W;
   W = Original-0.002f; const double Down = ReferenceObjective(P,S); const float Lower = W;
   W = Original;
   const double Numeric = (Up-Down)/(Upper-Lower), Error = std::abs(Numeric-Gradient[i]);
   PeakError = std::max(PeakError,Error);
   Check(Error < 0.00002+std::abs(Numeric)*0.001,"all actor/shared/critic gradients match independent finite differences");
  }
 }
 std::printf("Independent PPO finite differences: %d parameters x 9 cases, max error %.9f\n",P.PARAMETERS,PeakError);
 S.m_HookAllowed = true;
 S.m_Action = P.AIMS+3; S.m_Advantage = 0.5f; S.m_Return = 0.3f;
 std::array<float,P.HIDDEN> H; std::array<float,P.ACTIONS> Prob; P.Forward(S.m_Observation,H,Prob); S.m_Probability = Prob[S.m_Action];
 CNullMlPolicy::CGradient G; CNullMlPolicy::CStatistics Stats;
 Check(P.Gradient(&S,1,G,Stats),"Adam reference gradient available");
 auto Before = std::make_unique<CNullMlPolicy>(P);
 Check(P.Update(&S,1,nullptr,&Stats) && Stats.m_Result == CNullMlPolicy::EUpdateResult::APPLIED,"valid update is applied");
 for(int i = 0; i < P.PARAMETERS; ++i) {
  const double Grad = G[i]*std::min(1.0,0.5/(Stats.m_GradientNorm+1e-8));
  const double Expected = PolicyParameter(*Before,i)+0.0003*Grad/(std::abs(Grad)+1e-5);
  Check(std::abs(PolicyParameter(P,i)-Expected) < 1e-6,"first Adam step matches independent bias-corrected reference");
 }
 *Before = P; S.m_Probability *= 0.1f;
 Check(!P.Update(&S,1,nullptr,&Stats) && Stats.m_Result == CNullMlPolicy::EUpdateResult::KL_LIMIT && SamePolicy(P,*Before),"KL rejection is distinct and never mutates weights or Adam");
 S.m_Action = 1;
 Check(!P.Update(&S,1,nullptr,&Stats) && Stats.m_Result == CNullMlPolicy::EUpdateResult::INVALID && SamePolicy(P,*Before),"masked impossible action rejected atomically");
 S.m_Action = P.AIMS+3; P.Forward(S.m_Observation,H,Prob); S.m_Probability = Prob[S.m_Action];
 P.m_Variance.back() = -1; *Before = P;
 Check(!P.Update(&S,1,nullptr,&Stats) && SamePolicy(P,*Before),"late invalid optimizer entry cannot partially apply a batch");
}
