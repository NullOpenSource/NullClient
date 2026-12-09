#ifndef GAME_CLIENT_NULL_AUTH_H
#define GAME_CLIENT_NULL_AUTH_H

#include <base/time.h>
#include <engine/console.h>
#include <engine/http.h>

#include <game/client/component.h>

#include "tier.h"
#if !NULL_OPEN_SOURCE
#include "guard.h" // null_guard::Taint - woven into the seal so a debugger disarms the features
#endif
#include "auth_inline.h"

#include <cstdint>
#include <memory>
#include <string>

/**
 * Talks to the licence server: who is this, and what have they paid for.
 *
 * Read the whole of this note before trusting it, because the most important
 * thing it has to say is about what it does NOT do.
 *
 * -------------------------------------------------------------------------
 * WHAT THIS IS, AND WHAT IT IS NOT
 * -------------------------------------------------------------------------
 *
 * This is a login. It signs in against the server, keeps a short-lived session
 * token in memory, and answers "is this account entitled to tier X" for the rest
 * of the client to consult. That is genuinely useful and it is genuinely NOT
 * protection on its own.
 *
 * A login gate that lives on the player's machine is a single byte. Everything
 * below - the token, the entitlement flags, the "are we logged in" - is a value
 * in this process's memory, and a value in memory can be patched to whatever a
 * cracker wants. If the only thing standing between somebody and the features is
 * `if(Entitled())`, then the crack is `if(true)` and it is one instruction. No
 * amount of care in this file changes that, and pretending otherwise is how a
 * product ships feeling safe and is shared the same week.
 *
 * So this component is not the lock. It is the SOCKET the lock plugs into. The
 * actual protection is the next phase and it is a different shape: the valuable
 * modules ship ENCRYPTED, and a successful login is what returns the key that
 * decrypts them - in memory, per session, never to disk. Patch `Entitled()` to
 * true all you like; without the real key the code you unlocked is still
 * ciphertext. m_SessionKey below is where that key will live, and it is the whole
 * reason the login has to return something the client cannot fabricate rather
 * than a yes/no it can.
 *
 * Everything here is therefore built to that end: the token is never written to
 * disk, the entitlement is never trusted as a local default, and the server is
 * asked again rather than remembered. Read in that light, the design decisions
 * below stop looking paranoid and start looking like the minimum.
 */
class CNullAuth : public CComponent
{
	friend struct CNullAuthTestAccess;
	static bool SubscriptionWarningDue(int64_t Left, int64_t Frequency, bool AlreadyShown)
	{
		return !AlreadyShown && Left > 0 && Left <= 35 * 60 * Frequency;
	}
	static bool LostPaidTier(int Previous, int Next)
	{
		return (Previous & (TIER_PRO | TIER_ULTIMATE) & ~Next) != 0;
	}
	static bool VerifySubscriptionNotice(const uint8_t *pKey, const char *pAccount, const char *pDevice, const char *pId, int Seconds, const char *pSignature);
	static bool VerifySessionEnvelope(const uint8_t *pPublicKey, const char *pNonce, const char *pAccount, const char *pDevice, const char *pToken, const char *pKey, int Seconds, const char *pCaps, const char *pSignature);
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnRender() override;
	void OnConsoleInit() override;

	/**
	 * Where the account stands right now.
	 *
	 * A small machine rather than a pair of bools, because "logged in" and "not
	 * logged in" leave out the three states that actually matter to a UI: the
	 * request is in flight, the last attempt was refused, and the session that was
	 * good has expired. Told apart, a login screen can say which; folded together,
	 * it can only spin.
	 */
	enum EState
	{
		STATE_LOGGED_OUT = 0,
		STATE_LOGGING_IN,
		STATE_LOGGED_IN,
		STATE_FAILED,
		STATE_EXPIRED,
	};

	EState State() const { return m_State; }
	bool LoggedIn() const { return NULL_OPEN_SOURCE || (m_State == STATE_LOGGED_IN && m_CodeIntegrityChecked && !m_CodeIntegrityFailed && m_ExpiresAt > time_get()); }

	/**
	 * The graduated enforcement the server applies to an abused account (see the server's
	 * enforcement.ts / accounts.enforcement). Separate from a ban: reversible, with a Discord appeal.
	 *
	 *   ENFORCE_NONE  - normal.
	 *   ENFORCE_WARN  - signed in and playing, but the server flagged unusual activity; the UI shows a
	 *                   non-blocking notice pointing at the Discord ticket flow.
	 *   ENFORCE_LOCK  - the login is refused; the client will not run. The sign-in screen shows why and
	 *                   points at Discord. Cleared the moment the owner lifts it and the account signs
	 *                   in again.
	 *   ENFORCE_BURN  - lock, plus this install is marked burned locally so it keeps refusing across
	 *                   restarts (even offline) until a clean sign-in clears it - the "self-destruct".
	 */
	enum EEnforcement
	{
		ENFORCE_NONE = 0,
		ENFORCE_WARN,
		ENFORCE_LOCK,
		ENFORCE_BURN,
	};
	EEnforcement Enforcement() const { return m_Enforcement; }
	// The reason the server gave (English; a free-text detail line), "" when none.
	const char *EnforceReason() const { return m_aEnforceReason; }
	// True while the account is blocked from running the client (lock or burn).
	bool Blocked() const { return m_Enforcement == ENFORCE_LOCK || m_Enforcement == ENFORCE_BURN; }

	/**
	 * The tiers, as a bitmask so one account can hold more than one package.
	 *
	 * The hybrid model needs this: somebody may own a lifetime "Aimbot" package and
	 * a monthly "Ultimate" subscription at the same time, and those are separate
	 * grants with separate expiries on the server. What arrives here each login is
	 * the set the server says is live AT THIS MOMENT - a subscription that lapsed is
	 * simply absent from it, so nothing on the client has to know the difference
	 * between lifetime and subscription. It only ever asks "is this bit set now".
	 */
	enum
	{
		TIER_BASIC = 1 << 0,
		TIER_PRO = 1 << 1, // "Plus" to the customer
		TIER_ULTIMATE = 1 << 2, // "Elite" to the customer
	};

	/**
	 * The features, as their own bitmask, decided by the SERVER not the client.
	 *
	 * Tiers are what somebody bought; features are what that unlocks, and keeping
	 * them apart is the whole of "change the packages later without shipping a new
	 * client". The server maps the account's tiers to this set and seals it into
	 * the caps blob; the client only ever asks "is this bit on". Move a feature from
	 * Plus to Elite, add a feature, sell a one-off bundle - all of it is a server
	 * edit, and every client already in the wild obeys it on the next login.
	 *
	 * The bits are a stable contract with backend/src/features.ts and must not be
	 * renumbered - only appended to.
	 */
	enum
	{
		FEATURE_NEVERDIE = 1 << 0, // the survival core
		FEATURE_NEVERDIE_TUNE = 1 << 1, // its customisations
		FEATURE_DODGING = 1 << 2, // dodging shots
		FEATURE_HAMMERRANGE = 1 << 3, // staying out of hammer range
		FEATURE_EDGE = 1 << 4, // stepping off the edge
		FEATURE_HOLDING = 1 << 5, // holding your ground
		FEATURE_ANSWERING = 1 << 6, // answering back
		FEATURE_SERIAL = 1 << 7, // serial killer
		FEATURE_AIMBOT = 1 << 8, // the whole aimbot tab
		FEATURE_VISION = 1 << 9, // the whole vision tab
		FEATURE_MISC = 1 << 10, // the misc tab (bots, fake aim, flight, ...)
		FEATURE_VERSIONSPOOF = 1 << 11, // version spoof, carved out of misc
		FEATURE_DIAGNOSTICS = 1 << 12, // the diagnostics tab
		FEATURE_FLY = 1 << 13, // fly mode

		// Fine-grained sub-locks: a card stays visible and its parent feature may be
		// granted, but one option inside it is withheld. Kept as their own bits so a
		// tier can hand over a feature while still holding back a piece of it - which
		// is exactly what the Free/Plus split needs. Append only; never renumber.
		FEATURE_AIM_LASER = 1 << 14, // aimbot: laser
		FEATURE_AIM_BOMB = 1 << 15, // aimbot: grenade / bomb
		FEATURE_AIM_SHOTGUN = 1 << 16, // aimbot: shotgun
		FEATURE_HAMMER_HOLDER = 1 << 17, // hammer range: the "only who holds you" option
		FEATURE_MISC_MENUPLAY = 1 << 18, // misc: keep playing while the menu is open
		FEATURE_NEVERDIE_SPEND = 1 << 19, // never die: the "what it will spend" options
		FEATURE_DUMMY = 1 << 20, // running the survival stack for the dummy too
		FEATURE_WALLBOUNCE = 1 << 21, // aimbot: bouncing a laser off a wall onto a target behind it
		FEATURE_PROFILES = 1 << 22, // saving, loading and sharing settings profiles
		FEATURE_HIDE_CHAT = 1 << 23, // misc: hiding the chat bubble over the tee
		FEATURE_AIM_KNOCK = 1 << 24, // aimbot: hit for maximum knockback (Elite)
		FEATURE_AUTOGRENADE = 1 << 25, // combat: auto grenade - blast back whoever hooks you (Elite)
		FEATURE_TAS = 1 << 26, // the whole TAS recorder / editor / playback (Elite)
		FEATURE_V4 = 1 << 27, // client-side grouping: requires the server-signed Elite tier
		FEATURE_PAID_HOOKS = 1 << 28, // server-signed purchased Elite grant; absent from 4.0-free
	};

	/**
	 * Whether the account is entitled to a tier RIGHT NOW.
	 *
	 * Deliberately reads the live mask and nothing cached across a session boundary.
	 * And deliberately not the last word on anything valuable: see the class note.
	 * A feature calling this is fine for lighting up a menu row; a feature that is
	 * worth stealing must be gated by the decryption key, not by this returning
	 * true.
	 */
	bool Entitled(int Tier) const { return LoggedIn() && SealOk() && (m_Tiers & Tier) != 0; }

	/**
	 * Whether a feature may run RIGHT NOW. The gate the crown-jewel components
	 * actually ask, rather than Entitled() or LoggedIn() on their own.
	 *
	 * Three things at once, and the point is that they are three: signed in, AND
	 * holding a real session key, AND the tier is live. The key clause is what
	 * makes this more than a boolean to patch - m_SessionKey is non-empty only when
	 * a live login's caps blob actually decrypted, so forcing this true still leaves
	 * a client that never obtained the key a real login provides. Distributed across
	 * the components (each asks for itself) and hidden by the packer at ship, "just
	 * flip the bool" stops being one edit and becomes many, in code built to resist
	 * being read.
	 *
	 * It is also the kill switch and the heartbeat in one: when a session lapses,
	 * Logout() clears the key and this goes false mid-game, so a lost or revoked
	 * session stops the features without kicking the player from the server.
	 */
	bool Armed(int Tier) const { return LoggedIn() && (NULL_OPEN_SOURCE || !m_SessionKey.empty()) && SealOk() && (m_Tiers & Tier) != 0; }

	/** Armed for anything at all - a live, key-bearing session, tier aside. Used
	 * by features that are sold as one bundle rather than per tier. */
	bool Armed() const { return LoggedIn() && (NULL_OPEN_SOURCE || !m_SessionKey.empty()) && SealOk() && m_Tiers != 0; }

	/**
	 * Whether a specific FEATURE may run right now. What the crown-jewel components
	 * actually ask, so the paywall is per feature rather than per tier - which is
	 * what lets the same client serve Plus and Elite and whatever packages come
	 * later, each a different feature set the server decides.
	 *
	 * Same three-part strength as Armed(): live session, real key present, and the
	 * feature bit the server sealed into caps. A menu row consults this to decide
	 * GRANTED versus LOCKED; a component consults it to decide whether to do
	 * anything at all.
	 */
	bool Feature(int Feature) const
	{
		return LoggedIn() && (NULL_OPEN_SOURCE || !m_SessionKey.empty()) && SealOk() &&
			(Feature != FEATURE_PAID_HOOKS || (NULL_HAS_ELITE && NULL_BUILD_V4_HOOK_ACTIONS && (m_Tiers & TIER_ULTIMATE) != 0)) &&
			(Feature == FEATURE_V4 ? NULL_HAS_ELITE && (m_Tiers & TIER_ULTIMATE) != 0 : (m_Features & Feature) != 0);
	}

	/**
	 * The same decision as Feature(), but as a VALUE instead of a branch (Layer 3+4).
	 *
	 * Returns 0 exactly when Feature(f) would return true, and a wide word sourced from
	 * several unrelated members otherwise. On its own this is no harder to flip than
	 * Feature() - a call site still ends in one conditional jump - so it is not meant to
	 * be read as a gate on its own. Its job is to be FED to Feed() and then consumed,
	 * from a different point, through Bias(): a crown-jewel keeps its ordinary
	 * `if(!Feature(f)) return;` entry, and ALSO threads GateWord(f) through Feed()/Bias()
	 * into its own hot maths. On a real armed session the word is 0, so the drift is 0
	 * and nothing changes; but if the entry jump is patched out the feature runs while
	 * the word is still non-zero, that word trickles into the poison, and the output
	 * quietly drifts - from a site the entry patch never touched. Defeating the feature
	 * then needs the entry jump AND every Feed()/Bias() site found and cut, and the delay
	 * in Bias() hides which edit caused the drift.
	 */
	uint64_t GateWord(int Feature) const;

	// Output consumers use this value independently of Feature()/Armed() and
	// GateWord(). No allow-path conditional jump: only an intact, live session
	// produces all-one bits. This is a local barrier, not remote attestation.
	template<int FeatureId, bool SurvivalModule = false, int AdditionalFeature = 0>
	NULL_AUTH_INLINE uint32_t InputMask(bool RequireAdditional = false, bool RequireElite = false) const
	{
#if NULL_OPEN_SOURCE
		// All gameplay is compiled in; no account, session or remote module is needed.
		(void)RequireAdditional;
		(void)RequireElite;
		return UINT32_MAX;
#else
		uint64_t Difference = (m_Seal ^ ComputeSeal()) | ::null_guard::Taint();
		Difference |= (uint64_t)(m_State != STATE_LOGGED_IN);
		Difference |= (uint64_t)(!m_CodeIntegrityChecked | m_CodeIntegrityFailed);
		Difference |= (uint64_t)m_SessionKey.empty();
		Difference |= (uint64_t)(m_Seal == 0);
		Difference |= (uint64_t)(m_ExpiresAt <= time_get());
		Difference |= (uint64_t)(FeatureId == FEATURE_V4 ? !NULL_HAS_ELITE || (m_Tiers & TIER_ULTIMATE) == 0 : (m_Features & FeatureId) == 0);
		Difference |= (uint64_t)(SurvivalModule && !m_ModValid);
		Difference |= (uint64_t)(FeatureId == FEATURE_PAID_HOOKS && (!NULL_HAS_ELITE || !NULL_BUILD_V4_HOOK_ACTIONS || (m_Tiers & TIER_ULTIMATE) == 0));
		Difference |= (uint64_t)(RequireElite && (!NULL_HAS_ELITE || (m_Tiers & TIER_ULTIMATE) == 0));
		if constexpr(AdditionalFeature != 0)
			Difference |= (uint64_t)(RequireAdditional &&
				((m_Features & AdditionalFeature) != AdditionalFeature ||
				 (AdditionalFeature == FEATURE_DUMMY && !NULL_BUILD_DUMMY)));
		// Unsigned arithmetic: zero -> UINT32_MAX, any nonzero -> zero.
		return (uint32_t)(((Difference | (uint64_t(0) - Difference)) >> 63) - 1);
#endif
	}

	/**
	 * Layer 4 - the silent, delayed, dislocated tamper response.
	 *
	 * Feed() folds a gate word into the poison; a 0 word (a clean, armed session) never
	 * sets a bit, so on a real session the poison stays 0 and Bias() returns exactly 0.0
	 * forever - no drift, no cost, no false positive, because it is seeded by "a feature
	 * ran though its gate said no", which a legitimate client never does. A non-zero word
	 * (a flipped entry jump, a memory-edited mask, a tainted seal) makes the poison sticky
	 * and, only after a randomised number of hits, Bias() starts returning a small,
	 * non-deterministic drift. Add Bias() into an angle, a timing, a position: the
	 * corruption shows up far from the patch and cannot be traced back to one edit.
	 */
	void Feed(uint64_t GateWord) const;
	float Bias() const;

	/**
	 * Per-feature key, derived from the session key (Layer 1 key-necessity / Layer 6 seam).
	 *
	 * k = HMAC-SHA256(sessionKey, "null-feat" || featureId) - the standard domain-separated
	 * derivation ANTI_TAMPER.md 1 names. It is the thing no `if` can conjure: a client that never
	 * completed a real, device-bound login has no session key, so every feature key it derives is
	 * wrong, and anything that NEEDS the right key (the runtime-decrypt of an encrypted feature
	 * module, Layer 6) simply produces garbage rather than the feature - no branch to patch.
	 *
	 * Returns false and leaves aOut zeroed when there is no live keyed session, so a caller can
	 * never mistake "no key" for a usable one. No consumer yet - it is introduced ahead of the
	 * encrypted-module phase, exactly as m_SessionKey itself was - but it is the correct, tested
	 * primitive that phase will decrypt with, and it is cross-platform (HMAC-SHA256 only).
	 */
	bool DeriveFeatureKey(int Feature, uint8_t aOut[32]) const;

	/**
	 * Answers a server challenge (Layer 7 kill-pill / anti-replay seam).
	 *
	 * response = HMAC-SHA256(sessionKey, "null-chal" || nonce). The server sends a fresh random
	 * nonce each renew, the client can only produce the right response with the live session key,
	 * and a replayed old response never matches a new nonce - so a captured heartbeat cannot be
	 * looped to fake a live session. Returns false (output zeroed) with no keyed session. No
	 * consumer yet: the client half of the challenge-response the doc's Layer 7 describes, ready
	 * for the server to start issuing nonces without another client change.
	 */
	bool RespondToChallenge(const uint8_t *pNonce, size_t NonceLen, uint8_t aOut[32]) const;

	/**
	 * A HONEYPOT (ANTI_TAMPER.md decoy/tripwire). This is shaped and named to look like the master
	 * licence check - the obvious thing a cracker forces to true - but NO feature gate consults it;
	 * the real gates are Feature()/Armed(). It returns the genuine armed state, so a legitimate
	 * build behaves exactly as normal. Patching it to always return true unlocks nothing the
	 * cracker wants AND trips the tamper feed in OnRender (a forced-true decoy while the session is
	 * really unarmed), which primes the silent drift. The cracker spends time on the loudest,
	 * most-obvious target and is quietly punished for hitting it - established decoy-node practice
	 * (US 8,239,967; US 11,122,079).
	 */
	bool Activated() const;

	/**
	 * More honeypots (see Activated()). Each is a separate, juicily-named decoy that returns the
	 * genuine armed state and that NO feature gate consults, so a legitimate build is unchanged.
	 * They are written with different expressions (and each brushes a different bait string) so the
	 * linker keeps them as distinct functions - several obvious "force it true" targets rather than
	 * one. Forcing ANY of them true on an unarmed session trips the OnRender tamper feed, so the
	 * cracker need only take ONE bite to be poisoned; finding and neutralising every one is the
	 * cost. Each decoy's true-condition is a subset of the tripwire's real-armed test, so a
	 * legitimate armed session never trips.
	 */
	bool IsPremium() const;
	bool LicenseValid() const;
	bool ProUnlocked() const;
	// Two more decoys shaped like SECURITY-CRITICAL checks (an integrity verifier, a signature
	// check) rather than plain licence flags. An automated/AI reverser pattern-matches these as
	// "the check that must pass" and forces them true - the exact hint it trusts most because the
	// name looks load-bearing - which trips the tripwire. No real code path calls them.
	bool VerifyIntegrity() const;
	bool CheckSignature() const;
	// Decoy that looks like the loader for an ENCRYPTED FEATURE MODULE (Layer 6 bait): pairs with a
	// juicy random blob a reverser hunting for "the encrypted crown-jewel code" will find and waste
	// time trying to decrypt - there is no valid plaintext. Returns the genuine armed state; no real
	// code runs the blob. Forcing it true trips the tripwire like the other honeypots.
	bool ModuleAuthentic() const;

	/**
	 * Spreads the honeypot into the crown-jewel files (so a reverser finds "unlock" bait in
	 * aimbot/god mode/serial too, not only in auth). Each of those components holds a static
	 * "unlocked" bool that nothing ever sets and passes it here every tick. On a real session this
	 * is a no-op; if a memory scan flips that bool - the obvious per-feature "force unlock" target -
	 * while the session is unarmed, this primes the poison, so the flip unlocks nothing and quietly
	 * starts the drift. Written to feed only when NOT really armed, so a legit session never trips.
	 */
	void DecoyTrip(bool Forced) const;

	/**
	 * A DIFFERENT-SHAPED honeypot: a decoy activation-key / serial validator - the classic keygen
	 * target, unlike any of the flag/stamp decoys. Real code never calls it with a real key and it
	 * returns false for everything, so a legit run is unaffected. A cracker who patches it to return
	 * true (to "accept any key") is caught by a probe in OnRender that feeds the poison. Recognizing
	 * the stamp web or the unlock bools says nothing about this - separate reversing effort.
	 */
	bool CheckActivationKey(const char *pKey) const;

	/**
	 * The heaviest decoy: a COMPLETE fake licensing handshake, built to be the first thing an
	 * advanced LLM agent latches onto when it maps the binary and looks for "the license flow". It
	 * walks a real-looking state machine - INIT -> CHALLENGE (nonce) -> SIGN (HMAC-SHA256 over the
	 * nonce, the genuine primitive, so it survives scrutiny) -> VERIFY -> GRANT - and looks far more
	 * like a licence check than the real seal, which is mundane arithmetic. NOTHING real consumes
	 * its result: the drift/gates never read m_DecoyGranted. An agent that "solves" this flow (forces
	 * GRANT, patches VERIFY, sets the flag) has solved a decoy, unlocked nothing, and - because
	 * m_DecoyGranted mirrors the true armed state every tick - tripped the poison the instant the
	 * forced grant disagrees with reality on an unarmed session. Ticked once per frame in OnRender.
	 */
	void LicenseHandshakeTick() const;

	/**
	 * Layer 6 - the server-delivered never-die tuning module (ANTI_TAMPER_STATUS.md B.1).
	 *
	 * The tuning a good never-die needs is delivered inside the encrypted+signed caps, so it is present
	 * after a verified login. Missing modules have inert placeholders, not a usable local
	 * protection preset. ModuleReady requires a live session seal covering every tuning field.
	 * NeverdieMod hands the delivered values to consumers unchanged. These local checks can
	 * still be patched; they do not make the client immune to reverse engineering.
	 */
	struct SNullModule
	{
		// The 5 internal plan.cpp cost weights.
		float m_PlanTerminalError; // TERMINAL_ERROR_WEIGHT
		float m_PlanTerminalSpeed; // TERMINAL_SPEED_WEIGHT
		float m_PlanProgress; // PROGRESS_WEIGHT
		float m_PlanLateral; // LATERAL_WEIGHT
		float m_PlanErrorRampFloor; // ERROR_RAMP_FLOOR
		// The 3 god-mode settings that used to be menu sliders, now server-controlled.
		int m_ReactSpeedFast;
		int m_VetoHook;
		int m_HazardSpeed;
	};
	const SNullModule &NeverdieMod() const { return m_Mod; }
	bool ModuleReady() const { return m_ModValid && LoggedIn() && (NULL_OPEN_SOURCE || !m_SessionKey.empty()) && SealOk(); }

	/** The signed-in name, for the UI. Empty when logged out. */
	const char *Account() const { return m_aAccount; }

	/** Why the last attempt failed, in words, for the UI. Empty otherwise. */
	const char *Error() const { return m_aError; }

	/**
	 * Whether the server turned this build away for being too old (HTTP 426).
	 *
	 * Sticky once seen and cleared only when a login is attempted or succeeds, so the menu and the
	 * sign-in screen can show a plain "update your client" notice rather than leaving the player to
	 * guess why sign-in fails. It is the server's ALLOWED_BUILDS gate reflected back to the UI.
	 */
	bool Outdated() const { return m_Outdated; }

	/**
	 * The soft counterpart to Outdated(): the build is allowed and the player is signed in and
	 * playing, but the server advertises a newer one. Non-empty Latest() is the newer version's
	 * name; UpdateAvailable() is true whenever that is set while signed in. The menu shows a quiet
	 * "a new version is available" notice - never a block, since this build still works.
	 */
	const char *Latest() const { return m_aLatest; }
	bool UpdateAvailable() const { return LoggedIn() && m_aLatest[0] != '\0'; }

	/**
	 * Signs in. Asynchronous: this only starts the request and returns.
	 *
	 * The work is an HTTP round trip and it must not block the frame it is called
	 * on - the login screen stays responsive and the result is picked up in
	 * OnRender when it arrives. Calling this while a request is already in flight
	 * does nothing, so a mashed button is one login rather than ten.
	 */
	void Login(const char *pAccount, const char *pPassword, bool Remember = false);

	/** Drops the session from memory. Does not touch the server. */
	void Logout();

	/**
	 * Loads a remembered sign-in, decrypted, for the login screen to prefill. Returns true and
	 * fills the buffers only when "remember me" is on and a stored blob decrypts on THIS install -
	 * false, buffers left as passed, otherwise, including a config copied from another machine
	 * (the key is derived from this install's device id, so the blob will not decrypt there).
	 */
	bool LoadRemembered(char *pUser, size_t UserSize, char *pPass, size_t PassSize) const;

	/** Forgets any remembered sign-in - clears the encrypted store. */
	void ForgetRemembered();

private:
	EState m_State = STATE_LOGGED_OUT;
	// Set when the server rejects this build as too old (426); cleared on a login attempt/success.
	bool m_Outdated = false;
	// The newer build the server advertises on login, "" when we are on the latest (or none set).
	char m_aLatest[32] = "";

	/**
	 * The session token, in memory only.
	 *
	 * Never written to disk, and that is not an oversight to be tidied up later. A
	 * token on disk is a token that can be copied to another machine and shared,
	 * which is the entire thing device binding and short expiry exist to prevent -
	 * so persisting it would hand back exactly what the rest of the design spends
	 * its effort taking away. Signing in again on the next launch is a round trip;
	 * a shared login file is a business model with a hole in it.
	 */
	std::string m_Token;

	/**
	 * The decryption key a successful login returns, in memory only. Empty until
	 * the encrypted-module phase fills it.
	 *
	 * This is the load-bearing member of the whole subsystem even though nothing
	 * reads it yet. It is what makes the difference between a login that can be
	 * patched out and one that cannot: the key is not a permission the client
	 * checks, it is data the client is missing, and no `if` can conjure it.
	 */
	std::string m_SessionKey;

	// Delivered tuning; zero-initialized even before OnInit so the seal never hashes
	// uninitialized memory. Only a verified login can install the working profile.
	SNullModule m_Mod{};
	bool m_ModValid = false;
	void LoadModuleDefaults(); // set m_Mod to the baked defaults
	void ParseModule(const char *pJson); // fill m_Mod from a delivered module JSON

	int m_Tiers = 0;
	// The unlocked-feature set, from the decrypted caps. Server-decided; see the
	// FEATURE_* enum. Zero until a session's caps verify.
	int m_Features = 0;

	/**
	 * A seal over the entitlements, bound to the session key.
	 *
	 * Set once, at login, to ComputeSeal() of the tiers, the features and THIS session's
	 * key; every gate (Entitled/Armed/Feature) re-derives it and refuses when it does not
	 * match. Its whole job is the memory editor: finding m_Features and flipping it to
	 * all-ones no longer unlocks anything, because the seal it was signed with no longer
	 * fits and cannot be recomputed without the key - which a client that never had a real
	 * login does not hold. Zero means "no valid session". (A patch that forces a gate true
	 * still bypasses it; that path is what the shipped obfuscation is for.)
	 */
	uint64_t m_Seal = 0;
	uint64_t ComputeSeal() const;
	// The debugger taint is XORed into the comparison rather than tested on its own line: on a
	// clean process it is 0 and this is the plain seal check; under a debugger it is non-zero,
	// the sealed value no longer fits, and every gate goes false - and there is no "if
	// debugger" branch in it to find and remove, only an equality that quietly stops holding.
#if NULL_OPEN_SOURCE
	bool SealOk() const { return true; }
#else
	bool SealOk() const { return m_CodeIntegrityChecked && !m_CodeIntegrityFailed && m_Seal != 0 && (m_Seal ^ ::null_guard::Taint()) == ComputeSeal(); }
#endif
	bool CheckRuntimeIntegrity();
	bool ExpireSessionIfNeeded();
	bool m_CodeIntegrityChecked = false;
	bool m_CodeIntegrityFailed = false;

	/**
	 * Layer 4 poison state. Sticky and monotone: it only ever gathers evidence that a
	 * gate was run while it said no, and never clears within a session. Mutable because
	 * Feed()/Bias() are logically const observers of the licence state that a crown-jewel
	 * calls from its own const hot path. All three are 0 / inert on a clean session, so a
	 * legitimate client pays nothing and drifts never.
	 */
	mutable uint64_t m_Poison = 0; // OR of every non-zero gate word ever fed; 0 on a clean run
	mutable uint32_t m_PoisonHits = 0; // how many times a non-zero word was fed
	mutable uint64_t m_PoisonRng = 0x9E3779B97F4A7C15ull; // LCG state so the drift wanders
	// The delay, in poison hits, before drift begins - randomised per run from a runtime clock the
	// first time poison is seen, so a cracker cannot learn a fixed "it breaks after N seconds" and
	// reproduce it. 0 means "not chosen yet"; set lazily, and only ever on a tampered session.
	mutable uint32_t m_PoisonBudget = 0;
	// Phase machine for the drift, aimed squarely at an AUTOMATED (AI/script) attacker that patches
	// then A/B-tests: once poisoned, the drift alternates long QUIET windows and short ACTIVE bursts
	// (lengths randomised per run). A short automated test almost always lands in a quiet window and
	// reports "my patch works", so the agent commits to a wrong conclusion and ships a build that
	// then drifts in the field. Only ever advances on an already-tampered session -> a legit client
	// never touches it.
	mutable uint32_t m_PoisonPhaseEnd = 0;
	mutable bool m_PoisonActive = false;
	// A memory-editor honeypot: looks like a debug "unlock everything" backdoor a scan would love
	// to find and flip. Nothing in the code ever sets it true or gates on it; the OnRender tripwire
	// only READS it, and "true while the session is really unarmed" primes the poison. Always false
	// on a legitimate client, so it never trips one.
	mutable bool m_DevUnlockAll = false;
	// A decoy trial counter. Looks like the "days left" a cracker would max out to extend a trial;
	// nothing sets it or reads it to gate. Non-zero while unarmed trips the tripwire. Always 0 on a
	// legit client.
	mutable int m_TrialDaysLeft = 0;
	// Decoy master off-switch. Named to look like THE flag that turns the whole anti-tamper/drift
	// system off - the thing a cracker who found the drift goes hunting for (a "leaked internal note"
	// string even points them here). Nothing sets it or gates on it; setting it true while unarmed
	// trips the tripwire. Always false on a legit client -> zero false positives.
	mutable bool m_AntiTamperOff = false;
	// State for the decoy licensing handshake (see LicenseHandshakeTick). Pure theater for an LLM
	// tracing "the licence flow"; m_DecoyGranted mirrors the real armed state, so a forced grant on
	// an unarmed session trips the tripwire and a legit run never does.
	mutable int m_DecoyLicState = 0;
	mutable uint64_t m_DecoyNonce = 0;
	mutable uint64_t m_DecoySig = 0;
	mutable bool m_DecoyGranted = false;

	char m_aAccount[64] = "";
	std::string m_RequestNonce;
	std::string m_RequestAccount;
	int64_t m_RequestStarted = 0;
	char m_aError[128] = "";

	/**
	 * Enforcement state, read from the login response (warn on a 200, lock/burn on a 403) or, for
	 * burn, from the persistent local marker at startup. See EEnforcement.
	 */
	EEnforcement m_Enforcement = ENFORCE_NONE;
	char m_aEnforceReason[192] = "";
	// Burn: mark this install so it keeps refusing across restarts, and clear it on a clean sign-in.
	// Contained to the client's own save files - it never touches anything outside them.
	void ApplyBurn(const char *pReason);
	void LoadBurnMarker(); // at startup: sets ENFORCE_BURN if the marker is present
	void ClearBurnMarker(); // on a clean login: lets a lifted account run again

	/**
	 * When the session stops being valid, and when to renew it before then - both in
	 * MONOTONIC ticks (time_get units), not calendar time, so the system clock cannot
	 * be wound back to postpone expiry (ANTI_TAMPER.md 8.1). Set in Take().
	 *
	 * Short-lived on purpose - a token good for fifteen minutes that is renewed
	 * while in use is a token that is worthless the moment it stops being renewed,
	 * which is what a leaked or shared one looks like. The renew mark is earlier
	 * than the expiry so a slow round trip has room to finish before the old token
	 * dies.
	 */
	int64_t m_ExpiresAt = 0;
	int64_t m_RenewAt = 0;
	// Subscription deadline is distinct from the short-lived session lease.
	int64_t m_SubscriptionAt = 0;
	int64_t m_SubscriptionCheckAt = 0;
	int64_t m_SubscriptionNoticeUntil = 0;
	char m_aSubscriptionId[64] = {};
	char m_aWarnedSubscriptionId[64] = {};

	/**
	 * This installation's id, persisted, one per machine.
	 *
	 * Device binding starts here. The server ties a session to the machine that
	 * asked for it, so a token lifted off one machine is refused on another - and
	 * the thing that identifies the machine has to be stable across restarts, which
	 * a random id written once and read back is. It is a first step, not the last:
	 * a determined sharer can copy the id file too, so a stronger hardware
	 * fingerprint belongs in a later pass. What it stops today is the casual case,
	 * which is most of it.
	 */
	char m_aDeviceId[64] = "";
	void EnsureDeviceId();

	/**
	 * "Remember me" credential store.
	 *
	 * While a login is in flight these hold the plaintext to save if it succeeds; m_RememberPending
	 * says the box was ticked. On success SaveRemembered() enciphers "user\npassword" under a key
	 * derived from m_aDeviceId (RememberKey) into g_Config.m_NullLoginBlob - so the store is tied to
	 * this install and unreadable if the config is copied elsewhere. This is the one deliberate
	 * exception to "never remembered": the account owner opted in for their own convenience, and it
	 * is the credentials, not the session token, that are kept - the token is still never on disk.
	 */
	char m_aRememberUser[64] = "";
	char m_aRememberPass[64] = "";
	bool m_RememberPending = false;
	void SaveRemembered();
	void RememberKey(uint8_t aKey[32]) const;

	/**
	 * The request in flight, or null.
	 *
	 * One at a time, by construction: a second Login while one is running is
	 * dropped rather than queued, because two logins racing to write the same token
	 * is a bug with no upside.
	 */
	std::shared_ptr<IHttpRequest> m_pRequest;

	/** Which request is in flight, so the completion handler knows what it got. */
	enum EPending
	{
		PENDING_NONE = 0,
		PENDING_LOGIN,
		PENDING_RENEW,
		PENDING_HEARTBEAT,
	};
	EPending m_Pending = PENDING_NONE;

	/** When to send the next online-ping (the lightweight /heartbeat), 0 when not logged in. */
	int64_t m_HeartbeatAt = 0;

	/** Builds the JSON body common to login, renew and heartbeat. Signal, when non-zero, rides along
	 *  as tamper telemetry (only the heartbeat sends it). */
	void Post(const char *pPath, const char *pAccount, const char *pPassword, uint32_t Signal = 0);

	/**
	 * A bitmask of tamper tells to report to the server on the heartbeat (Layer: telemetry). 0 on a
	 * clean client, so a legitimate session never reports and pays nothing. Non-zero folds in the
	 * debugger/self-checksum taint, a seal that no longer fits, and a tripped honeypot - visibility
	 * for the owner and evidence for the terms, never a client-side branch that gates anything.
	 */
	uint32_t TamperSignal() const;
	// The last signal reported, so an unchanged tamper state is not re-sent every ping; reset on login.
	uint32_t m_LastTamperSignal = 0;

	/** Reads a finished request into the session, or into an error. */
	void Take(bool Renew);

	void Renew();

	/**
	 * The online-ping between renews: POSTs /heartbeat every few minutes so the site's
	 * active-player count reflects who is really online, and so a server-side revoke (a ban,
	 * a second-device sign-in) drops the tier within a ping instead of at the next renew.
	 */
	void Heartbeat();
	// Standalone usage reporting is separate from licence renewal and never gates play.
	void ReportPresence();
	/** Reads a finished /heartbeat: a 401 ends the session, anything else is left to run. */
	void TakeHeartbeat();

	static void ConLogin(IConsole::IResult *pResult, void *pUserData);
	static void ConLogout(IConsole::IResult *pResult, void *pUserData);
};

#endif
