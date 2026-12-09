// Deterministic generated courses: no downloaded maps and no scripted actions.
struct CMlCourse
{
 CCollision m_Collision;
 std::vector<CTile> m_Tiles = std::vector<CTile>(64*32), m_Front = std::vector<CTile>(64*32);
 CTuningParams m_Tune;
 CMapBugs m_Bugs;
 int m_Kind;
 explicit CMlCourse(int Kind) : m_Kind(Kind) {
  m_Collision.m_Width = 64; m_Collision.m_Height = 32;
  m_Collision.m_pTiles = m_Tiles.data(); m_Collision.m_pFront = m_Front.data();
  if(Kind == 3) { m_Tune.m_GroundJumpImpulse = 0; m_Tune.m_AirJumpImpulse = 0; }
  Layout(0);
 }
 void Layout(int Shift) {
  for(auto &T : m_Tiles) T.m_Index = TILE_AIR;
  for(int x = 0; x < 64; ++x) m_Tiles[12*64+x].m_Index = TILE_SOLID;
  if(m_Kind == 1) m_Tiles[11*64+15+Shift].m_Index = TILE_SOLID;
  if(m_Kind == 2) for(int x = 15+Shift; x <= 16+Shift; ++x) m_Tiles[11*64+x].m_Index = TILE_FREEZE;
  if(m_Kind == 3) for(int x = 0; x < 64; ++x) m_Tiles[2*64+x].m_Index = TILE_SOLID;
 }
 vec2 Start(int Shift = 0) const { return vec2(320+Shift*16.0f,368); }
 vec2 Goal(int Shift = 0) const { return m_Kind == 3 ? vec2(320+Shift*16.0f,128) : vec2(640+Shift*16.0f,368); }
};
static void CurriculumBenchmark()
{
 std::ofstream Report("ml-curriculum-results.json");
 Report << "{\"schema\":1,\"training_updates\":640,\"production_scheduler\":true,\"held_out_used_for_selection\":false,\"runs\":[";
 bool First = true;
 for(unsigned Seed : {1u,17u,131u}) {
  CNullMl Ml; Check(Ml.Configure(4),"generated curriculum allocates tasks");
  CNullMlTestAccess::ShareAll(Ml);
  std::array<std::unique_ptr<CMlCourse>,4> Courses;
  auto &M = *CNullMlTestAccess::Get(Ml,0).m_Model;
  M.m_Policy = CNullMlPolicy(Seed);
  for(int Task = 0; Task < 4; ++Task) {
   Courses[Task] = std::make_unique<CMlCourse>(Task); auto &C = *Courses[Task];
   auto &E = CNullMlTestAccess::Get(Ml,Task);
   CNullSimTestAccess::Init(E.m_Sim,C.m_Collision,&C.m_Tune,C.m_Bugs);
   E.m_Start = C.Start(); E.m_Goal = C.Goal(); E.m_HasStart = E.m_HasGoal = true;
   E.m_Seconds = 6; E.m_Limit = 300; E.m_Sim.SetSandboxStart(E.m_Start);
   Check(CNullMlTestAccess::Reset(Ml,E),"generated task uses real prediction physics");
  }
  auto Evaluation = [&](bool HeldOut) {
   std::array<int,4> Wins{};
   for(int Task = 0; Task < 4; ++Task) {
    auto &C = *Courses[Task]; auto &E = CNullMlTestAccess::Get(Ml,Task);
    for(int Trial = 0; Trial < 3; ++Trial) {
     const int Shift = HeldOut ? (Trial%2 ? -1 : 1) : 0;
     C.Layout(Shift); E.m_Start = C.Start(Shift); E.m_Goal = C.Goal(Shift); E.m_Sim.SetSandboxStart(E.m_Start);
     Check(CNullMlTestAccess::Reset(Ml,E),"evaluation starts independently");
     auto Core = E.m_Sim.Char()->GetCore(); Core.m_Vel.x = (Trial-1)*(HeldOut ? 2.0f : 1.0f); E.m_Sim.Char()->SetCore(Core);
     for(int Decision = 0; Decision < 151 && !E.m_Done; ++Decision) Check(CNullMlTestAccess::Advance(Ml,E,true),"course evaluation advances");
     Wins[Task] += E.m_Success;
    }
    C.Layout(0); E.m_Start = C.Start(); E.m_Goal = C.Goal(); E.m_Sim.SetSandboxStart(E.m_Start);
    Check(CNullMlTestAccess::Reset(Ml,E),"evaluation restores training layout");
   }
   return Wins;
  };
  const auto Initial = Evaluation(true);
  M.m_Speed = 100;
  for(int Task = 0; Task < 4; ++Task) Check(Ml.Train(Task,true),"generated tasks start the production learner");
  int LastPrinted = -1;
  for(int Frame = 0; Frame < 3000000 && (M.m_Updates < 640 || M.m_Evaluating || M.m_Restarting); ++Frame) {
   CNullMlTestAccess::Frame(Ml,0.1f);
   Check(!M.m_LearningError,"production curriculum has no numeric failures");
   if(M.m_LastEvaluationUpdate >= 0 && M.m_LastEvaluationUpdate%20 == 0 && M.m_LastEvaluationUpdate != LastPrinted) {
    LastPrinted = M.m_LastEvaluationUpdate;
    std::printf("Curriculum seed %u update %d: latest %.1f%% best %.1f%% recoveries %d\n",Seed,LastPrinted,M.m_LastScore/10,M.m_BestScore/10,M.m_Recoveries); std::fflush(stdout);
   }
  }
  Check(M.m_Updates == 640 && M.m_HasBest && M.m_BestTaskRates.size() == 4,"production curriculum completes its fixed budget");
  const auto TrainingRates = M.m_BestTaskRates;
  M.m_Policy = M.m_Best; const auto Final = Evaluation(true);
  if(!First) Report << ','; First = false;
  Report << "{\"seed\":" << Seed << ",\"courses\":[";
  const char *Names[] = {"walk","jump_obstacle","freeze_crossing","hook_ascent"};
  for(int Task = 0; Task < 4; ++Task) {
   if(Task) Report << ',';
   Report << "{\"name\":\"" << Names[Task] << "\",\"trials\":3,\"initial_holdout_wins\":" << Initial[Task] << ",\"selection_trials\":9,\"best_training_wins\":" << (int)std::round(TrainingRates[Task]*9) << ",\"final_holdout_wins\":" << Final[Task] << '}';
   std::printf("Seed %u %s: holdout %d/3 -> %d/3, selection %.0f/9\n",Seed,Names[Task],Initial[Task],Final[Task],TrainingRates[Task]*9);
  }
  Report << "]}"; Report.flush(); Ml.OnReset();
 }
 Report << "]}\n";
 Check(Report.good(),"curriculum report saved");
}
