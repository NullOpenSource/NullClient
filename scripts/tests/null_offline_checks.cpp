#include <game/client/null/auth.h>
#include <cstdio>
#include <cstdlib>

// This probe attaches no engine, console, storage or HTTP interfaces. Any attempt
// by standalone auth to initialize them is an error, rather than a mock success.
void CComponentInterfaces::OnInterfacesInit(CGameClient *) { std::abort(); }
// The no-interface probe must not attempt network activity.
void CNullAuth::ReportPresence() { std::abort(); }
static void Check(bool Good) { if(!Good) std::abort(); }
int main()
{
 static_assert(NULL_OPEN_SOURCE && NULL_HAS_ELITE && NULL_BUILD_V4_HOOK_ACTIONS);
 static_assert(!NULL_BUILD_GUARD);
 CNullAuth Auth;
 Check(Auth.LoggedIn()); // menu is accessible even before component initialization
 Auth.OnInit();
 Check(Auth.Armed() && Auth.Entitled(CNullAuth::TIER_ULTIMATE));
 for(int Bit = 0; Bit <= 28; ++Bit) Check(Auth.Feature(1 << Bit));
 Check(Auth.ModuleReady());
 const auto Mod = Auth.NeverdieMod();
 Check(Mod.m_PlanTerminalError == 6 && Mod.m_PlanTerminalSpeed == 20 && Mod.m_PlanProgress == 12);
 Check(Mod.m_PlanLateral == 3 && Mod.m_PlanErrorRampFloor == 0.25f);
 Check(Mod.m_ReactSpeedFast == 30 && Mod.m_VetoHook == 12 && Mod.m_HazardSpeed == 0);
 Check((Auth.InputMask<CNullAuth::FEATURE_PAID_HOOKS, true, CNullAuth::FEATURE_DUMMY>(true, true) == UINT32_MAX));
 Auth.Feed(UINT64_MAX); Auth.DecoyTrip(true);
 Check(Auth.Bias() == 0 && Auth.GateWord(CNullAuth::FEATURE_NEVERDIE) == 0);
 Auth.Login("ignored", "ignored", true); Auth.Logout(); Auth.ForgetRemembered();
 Auth.OnConsoleInit();
 for(int i = 0; i < 10000; ++i) Auth.OnRender();
 Check(Auth.LoggedIn() && Auth.Feature(CNullAuth::FEATURE_TAS) && Auth.ModuleReady());
 Check(!Auth.Blocked() && !Auth.Outdated() && !Auth.UpdateAvailable());
 char User[8] = "keep", Pass[8] = "keep";
 Check(!Auth.LoadRemembered(User, sizeof(User), Pass, sizeof(Pass)));
 Check(User[0] == 'k' && Pass[0] == 'k');
 std::puts("PASS standalone Elite: every feature, real tuning, input masks, no licence lifecycle or interfaces");
}
