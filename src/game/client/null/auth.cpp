#include "auth.h"

#if NULL_OPEN_SOURCE

#include <base/mem.h>
#include <limits>

// Standalone distribution: no licence traffic, device IDs, stored credentials,
// expiry, integrity enforcement or tamper-response behaviour.
void CNullAuth::OnInit()
{
	m_State = STATE_LOGGED_IN;
	m_Tiers = TIER_BASIC | TIER_PRO | TIER_ULTIMATE;
	m_Features = (FEATURE_PAID_HOOKS << 1) - 1;
	m_ExpiresAt = std::numeric_limits<int64_t>::max();
	m_CodeIntegrityChecked = true;
	m_CodeIntegrityFailed = false;
	LoadModuleDefaults();
}

void CNullAuth::LoadModuleDefaults()
{
	// Working backend defaults, not the commercial build's inert placeholders.
	m_Mod = {6.0f, 20.0f, 12.0f, 3.0f, 0.25f, 30, 12, 0};
	m_ModValid = true;
}

void CNullAuth::OnRender()
{
	if(GameClient() != nullptr)
		ReportPresence();
}
void CNullAuth::OnConsoleInit() {}
void CNullAuth::Login(const char *, const char *, bool) {}
void CNullAuth::Logout() {}
bool CNullAuth::LoadRemembered(char *, size_t, char *, size_t) const { return false; }
void CNullAuth::ForgetRemembered() {}
uint64_t CNullAuth::GateWord(int) const { return 0; }
void CNullAuth::Feed(uint64_t) const {}
float CNullAuth::Bias() const { return 0.0f; }
void CNullAuth::DecoyTrip(bool) const {}
uint64_t CNullAuth::ComputeSeal() const { return 0; }
bool CNullAuth::DeriveFeatureKey(int, uint8_t aOut[32]) const { mem_zero(aOut, 32); return false; }
bool CNullAuth::RespondToChallenge(const uint8_t *, size_t, uint8_t aOut[32]) const { mem_zero(aOut, 32); return false; }

#else
#error "This open-source distribution requires -DNULL_OPEN_SOURCE=ON."
#endif // NULL_OPEN_SOURCE
