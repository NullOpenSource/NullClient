#include <base/str.h>
#include <engine/shared/config.h>
#include <game/client/components/menus.h>
#include <game/client/gameclient.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>
#include "ml_route.h"
#include <algorithm>
void CMenus::RenderSettingsMl(CUIRect MainView)
{
 auto &Ml = GameClient()->m_NullMl;
 static CButtonContainer s_Buttons[14], s_Tasks[CNullMl::MAX_TASKS];
 static std::vector<CButtonContainer> s_ModelButtons;
 static std::vector<std::string> s_Models;
 static int s_Page = 0, s_Seconds, s_Sliders[6];
 static bool s_Refresh = true, s_Advanced = false, s_Diagnostics = false;
 static CScrollRegion s_Scroll;
 static const char *s_pStatus = "";
 auto Model = Ml.SelectedModel();
 if(!Model) s_Page = 0;
 if(s_Page == 2 && (!Ml.Environment(Ml.m_Selected) || Ml.Environment(Ml.m_Selected)->m_Model != Model)) s_Page = 1;
 if(s_Refresh) { Ml.CollectModels(s_Models); s_ModelButtons.resize(s_Models.size()); s_Refresh = false; }
 s_Scroll.Begin(&MainView);
 CUIRect Row, Left, Right;
 const auto Label = [&](const char *p, float Size = 13.0f) { MainView.HSplitTop(26, &Row, &MainView); s_Scroll.AddRect(Row); Ui()->DoLabel(&Row, p, Size, TEXTALIGN_ML); };
 const auto Buttons = [&]() { MainView.HSplitTop(8, nullptr, &MainView); MainView.HSplitTop(30, &Row, &MainView); s_Scroll.AddRect(Row); Row.VSplitMid(&Left, &Right, 8); };
 Label("ML", 22);
 if(s_Page == 0) {
  Label(Localize("Models"), 17);
  Buttons();
  if(DoButton_Menu(&s_Buttons[0], Localize("New model"), 0, &Left)) {
   if(Ml.NewModel()) { Model = Ml.SelectedModel(); Ml.SaveModel(*Model); s_Page = 1; s_pStatus = ""; }
   else s_pStatus = "Maximum 16 loaded models";
  }
  if(DoButton_Menu(&s_Buttons[1], Localize("Refresh"), 0, &Right)) s_Refresh = true;
  for(size_t i = 0; i < s_Models.size(); ++i) {
   Buttons();
   if(DoButton_Menu(&s_ModelButtons[i], s_Models[i].c_str(), 0, &Row)) {
    if(Ml.OpenModel(s_Models[i].c_str())) { s_Page = 1; s_pStatus = ""; }
    else s_pStatus = "Cannot load model: invalid file or workspace full";
    break;
   }
  }
 } else if(s_Page == 1) {
  Label(Model->m_Name.c_str(), 17);
  Label(Localize("All tasks here train the same model."));
  Buttons();
  if(DoButton_Menu(&s_Buttons[2], Localize("Models"), 0, &Left)) { s_Page = 0; s_Refresh = true; }
  if(DoButton_Menu(&s_Buttons[0], Localize("New task"), 0, &Right)) {
   const int Id = Ml.AddTask();
   if(Id >= 0) { Ml.SaveModel(*Model); s_Page = 2; s_pStatus = ""; }
   else s_pStatus = "Maximum 64 tasks in workspace";
  }
  Buttons();
  Ui()->DoScrollbarOption(&s_Sliders[5], &Model->m_Speed, &Left, Localize("Training speed"), 1, 100);
  if(Model->m_HasBest && DoButton_Menu(&s_Buttons[8], Localize("Continue from best"), 0, &Right)) Ml.RestoreBest();
    bool Running = false;
  for(int Id = 0; Id < Ml.Count(); ++Id) Running |= Ml.Environment(Id)->m_Model == Model && Ml.Environment(Id)->m_Training;
  char aText[160]; str_format(aText, sizeof(aText), Localize("Updates: %d | %s"), Model->m_Updates, Model->m_Evaluating ? Localize("Evaluating") : Model->m_Updating || Model->m_Preparing ? Localize("Updating weights") : Running ? Localize("Collecting experience") : Localize("Paused")); Label(aText);
  if(Model->m_HasBest && Model->m_Suite) { str_format(aText, sizeof(aText), Localize("Best evaluation success: %.1f%%"), std::clamp(Model->m_BestScore / 10, 0.0f, 100.0f)); Label(aText); }
  if(Model->m_LastScore >= 0) { str_format(aText, sizeof(aText), Localize("Latest evaluation success: %.1f%%"), std::clamp(Model->m_LastScore / 10, 0.0f, 100.0f)); Label(aText); }
  Label(Localize("The training tee explores. Evaluation measures learned performance."));
  if(Model->m_LearningError) Label(Localize("Learning paused: invalid update. Restore best or reopen the model."));
  Buttons();
  if(DoButton_Menu(&s_Buttons[11], Localize("Learning diagnostics"), s_Diagnostics, &Left)) s_Diagnostics ^= true;
  if(s_Diagnostics) {
   str_format(aText,sizeof(aText),Localize("Last evaluation at update: %d"),Model->m_LastEvaluationUpdate); Label(aText);
   str_format(aText,sizeof(aText),Localize("Session decisions: %llu | Applied batches: %d"),(unsigned long long)Model->m_CollectedDecisions,Model->m_AppliedBatches); Label(aText);
   str_format(aText,sizeof(aText),"KL %.4f | Entropy %.3f | Clip %.1f%%",Model->m_Statistics.m_Kl,Model->m_Statistics.m_Entropy,100*Model->m_Statistics.m_ClipFraction); Label(aText);
   str_format(aText,sizeof(aText),Localize("KL stops: %d | Invalid updates: %d | Recoveries: %d"),Model->m_KlStops,Model->m_InvalidUpdates,Model->m_Recoveries); Label(aText);
  }
  Buttons();
  if(DoButton_Menu(&s_Buttons[10], Localize("Close model"), 0, &Left)) {
   if(Ml.CloseModel()) { s_Page = 0; s_Refresh = true; s_pStatus = ""; s_Scroll.End(); return; }
   s_pStatus = "Save failed — check disk access";
  }
  int Number = 0;
  for(int Id = 0; Id < Ml.Count(); ++Id) {
   const auto *E = Ml.Environment(Id); if(E->m_Model != Model) continue;
   str_format(aText, sizeof(aText), Localize("Task %d - %s"), ++Number, E->m_Training ? Localize("Training") : Localize("Paused")); Buttons();
   if(DoButton_Menu(&s_Tasks[Id], aText, 0, &Row)) { Ml.m_Selected = Id; s_Page = 2; s_pStatus = ""; }
  }
  if(!Number) Label(Localize("Create a task, then choose its start and goal."));
  Label(Model->m_SaveOk ? Localize("Automatically saved every 5 seconds") : Localize("Save failed — check disk access"));
 } else {
  auto *E = const_cast<CNullMl::CEnvironment *>(Ml.Environment(Ml.m_Selected));
  Label(Model->m_Name.c_str(), 17);
  Buttons();
  if(DoButton_Menu(&s_Buttons[2], Localize("Tasks"), 0, &Left)) { s_Page = 1; s_pStatus = ""; }
  if(DoButton_Menu(&s_Buttons[3], Localize("Follow training tee"), g_Config.m_NullMlFollow, &Right)) g_Config.m_NullMlFollow ^= 1;
  Buttons();
  if(DoButton_Menu(&s_Buttons[4], Localize("Choose start on map"), E->m_HasStart, &Left)) Ml.BeginPointSelection(Ml.m_Selected, false);
  if(DoButton_Menu(&s_Buttons[5], Localize("Choose goal on map"), E->m_HasGoal, &Right)) Ml.BeginPointSelection(Ml.m_Selected, true);
  Label(Localize("Click a tile. Right-click or Escape cancels."));
  if(E->m_Route && !E->m_Route->Ready()) Label(Localize("Preparing paths around walls..."));
  if(Model->m_HasBest) {
   Buttons();
   if(DoButton_Menu(&s_Buttons[12], Ml.Previewing(Ml.m_Selected) ? Localize("Stop best preview") : Localize("Watch best at normal speed"), 0, &Row)) {
    if(Ml.Previewing(Ml.m_Selected)) Ml.StopPreview();
    else if(!Ml.StartPreview(Ml.m_Selected)) s_pStatus = "Choose valid points on this map; disable bridge; maximum 256 active clones";
   }
   if(Ml.Previewing(Ml.m_Selected)) Label(Localize("Watching a fixed best snapshot. Training continues separately."));
  }
  if(!E->m_Training) {
   const float OldSeconds = E->m_Seconds; const int OldGoal = E->m_GoalReward, OldDeath = E->m_DeathPenalty, OldFreeze = E->m_FreezePenalty;
   Buttons(); s_Seconds = (int)E->m_Seconds;
   Ui()->DoScrollbarOption(&s_Sliders[0], &s_Seconds, &Left, Localize("Seconds per attempt"), 1, 120); E->m_Seconds = (float)s_Seconds;
   Ui()->DoScrollbarOption(&s_Sliders[1], &E->m_CloneCount, &Right, Localize("Total clones"), 1, CNullMl::MAX_CLONES);
   Buttons();
   if(DoButton_Menu(&s_Buttons[7], Localize("Advanced rewards"), s_Advanced, &Left)) s_Advanced ^= true;
   if(DoButton_Menu(&s_Buttons[9], Localize("Delete task"), 0, &Right)) { Ml.RemoveTask(Ml.m_Selected); s_Page = 1; s_Scroll.End(); return; }
   if(s_Advanced) {
    Buttons(); Ui()->DoScrollbarOption(&s_Sliders[2], &E->m_GoalReward, &Left, Localize("Goal reward"), 25, 200);
    Ui()->DoScrollbarOption(&s_Sliders[3], &E->m_DeathPenalty, &Right, Localize("Death penalty"), 1, 100);
    Buttons(); Ui()->DoScrollbarOption(&s_Sliders[4], &E->m_FreezePenalty, &Left, Localize("Freeze entry penalty"), 1, 50);
   }
   if(OldSeconds != E->m_Seconds || OldGoal != E->m_GoalReward || OldDeath != E->m_DeathPenalty || OldFreeze != E->m_FreezePenalty) Ml.TaskEdited(Ml.m_Selected);
  }
  Buttons();
  if(DoButton_Menu(&s_Buttons[6], E->m_Training ? Localize("Pause") : Localize("Start learning"), 0, &Row))
   s_pStatus = Ml.Train(Ml.m_Selected, !E->m_Training) ? "" : "Choose valid points on this map; disable bridge; maximum 256 active clones";
  char aText[160]; str_format(aText, sizeof(aText), Localize("Attempts: %d | Successes: %d | Reward: %.2f"), E->m_Episode, E->m_Successes, E->m_TotalReward); Label(aText);
  str_format(aText, sizeof(aText), Localize("Attempt time: %.1f / %.1f seconds"), E->m_Tick / 50.0f, E->m_Limit / 50.0f); Label(aText);
  if(Model->m_Suite && Model->m_LastScore >= 0) for(size_t i = 0; i < Model->m_Evaluations.size() && i < Model->m_LastTaskRates.size() && i < Model->m_BestTaskRates.size(); ++i) {
   if(Model->m_Evaluations[i]->m_EvaluationSource == E) {
    str_format(aText,sizeof(aText),Localize("Task evaluation: latest %.1f%% | best %.1f%%"),100*Model->m_LastTaskRates[i],100*Model->m_BestTaskRates[i]); Label(aText); break;
   }
  }
  Label(Localize("Camera follow off: keep playing with your own tee."));
 }
 if(*s_pStatus) Label(Localize(s_pStatus));
 s_Scroll.End();
}
