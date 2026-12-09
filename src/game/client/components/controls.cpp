/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "controls.h"

#include <game/client/null/tier.h>

#include <base/dbg.h>
#include <base/mem.h>
#include <base/time.h>
#include <base/vmath.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <generated/protocol.h>

#include <game/client/components/camera.h>
#include <game/client/components/chat.h>
#include <game/client/components/menus.h>
#include <game/client/components/scoreboard.h>
#include <game/client/gameclient.h>
#include <game/collision.h>

#include <algorithm>

CControls::CControls()
{
	mem_zero(&m_aLastData, sizeof(m_aLastData));
	std::fill(std::begin(m_aMousePos), std::end(m_aMousePos), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aMousePosOnAction), std::end(m_aMousePosOnAction), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aTargetPos), std::end(m_aTargetPos), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aMouseInputType), std::end(m_aMouseInputType), EMouseInputType::ABSOLUTE);
}

void CControls::OnReset()
{
	ResetInput(0);
	ResetInput(1);

	for(int &AmmoCount : m_aAmmoCount)
		AmmoCount = 0;

	m_LastSendTime = 0;
}

void CControls::ResetInput(int Dummy)
{
	m_aLastData[Dummy].m_Direction = 0;
	// simulate releasing the fire button
	if((m_aLastData[Dummy].m_Fire & 1) != 0)
		m_aLastData[Dummy].m_Fire++;
	m_aLastData[Dummy].m_Fire &= INPUT_STATE_MASK;
	m_aLastData[Dummy].m_Jump = 0;
	m_aInputData[Dummy] = m_aLastData[Dummy];

	m_aInputDirectionLeft[Dummy] = 0;
	m_aInputDirectionRight[Dummy] = 0;
}

void CControls::OnPlayerDeath()
{
	for(int &AmmoCount : m_aAmmoCount)
		AmmoCount = 0;
}

struct CInputState
{
	CControls *m_pControls;
	int *m_apVariables[NUM_DUMMIES];
};

void CControls::ConKeyInputState(IConsole::IResult *pResult, void *pUserData)
{
	CInputState *pState = (CInputState *)pUserData;

	if(pState->m_pControls->GameClient()->m_GameInfo.m_BugDDRaceInput && pState->m_pControls->GameClient()->m_Snap.m_SpecInfo.m_Active)
		return;

	*pState->m_apVariables[g_Config.m_ClDummy] = pResult->GetInteger(0);
}

void CControls::ConKeyInputCounter(IConsole::IResult *pResult, void *pUserData)
{
	CInputState *pState = (CInputState *)pUserData;

	if((pState->m_pControls->GameClient()->m_GameInfo.m_BugDDRaceInput && pState->m_pControls->GameClient()->m_Snap.m_SpecInfo.m_Active) || pState->m_pControls->GameClient()->m_Spectator.IsActive())
		return;

	int *pVariable = pState->m_apVariables[g_Config.m_ClDummy];
	if(((*pVariable) & 1) != pResult->GetInteger(0))
		(*pVariable)++;
	*pVariable &= INPUT_STATE_MASK;
}

struct CInputSet
{
	CControls *m_pControls;
	int *m_apVariables[NUM_DUMMIES];
	int m_Value;
};

void CControls::ConKeyInputSet(IConsole::IResult *pResult, void *pUserData)
{
	CInputSet *pSet = (CInputSet *)pUserData;
	if(pResult->GetInteger(0))
	{
		*pSet->m_apVariables[g_Config.m_ClDummy] = pSet->m_Value;
	}
}

void CControls::ConKeyInputNextPrevWeapon(IConsole::IResult *pResult, void *pUserData)
{
	CInputSet *pSet = (CInputSet *)pUserData;
	ConKeyInputCounter(pResult, pSet);
	pSet->m_pControls->m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = 0;
}

void CControls::OnConsoleInit()
{
	// game commands
	{
		static CInputState s_State = {this, {&m_aInputDirectionLeft[0], &m_aInputDirectionLeft[1]}};
		Console()->Register("+left", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Move left");
	}
	{
		static CInputState s_State = {this, {&m_aInputDirectionRight[0], &m_aInputDirectionRight[1]}};
		Console()->Register("+right", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Move right");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Jump, &m_aInputData[1].m_Jump}};
		Console()->Register("+jump", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Jump");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Hook, &m_aInputData[1].m_Hook}};
		Console()->Register("+hook", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Hook");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Fire, &m_aInputData[1].m_Fire}};
		Console()->Register("+fire", "", CFGFLAG_CLIENT, ConKeyInputCounter, &s_State, "Fire");
	}
	{
		static CInputState s_State = {this, {&m_aShowHookColl[0], &m_aShowHookColl[1]}};
		Console()->Register("+showhookcoll", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Show Hook Collision");
	}

	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 1};
		Console()->Register("+weapon1", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to hammer");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 2};
		Console()->Register("+weapon2", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to gun");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 3};
		Console()->Register("+weapon3", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to shotgun");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 4};
		Console()->Register("+weapon4", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to grenade");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 5};
		Console()->Register("+weapon5", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to laser");
	}

	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_NextWeapon, &m_aInputData[1].m_NextWeapon}, 0};
		Console()->Register("+nextweapon", "", CFGFLAG_CLIENT, ConKeyInputNextPrevWeapon, &s_Set, "Switch to next weapon");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_PrevWeapon, &m_aInputData[1].m_PrevWeapon}, 0};
		Console()->Register("+prevweapon", "", CFGFLAG_CLIENT, ConKeyInputNextPrevWeapon, &s_Set, "Switch to previous weapon");
	}
}

void CControls::OnMessage(int Msg, void *pRawMsg)
{
	if(Msg == NETMSGTYPE_SV_WEAPONPICKUP)
	{
		CNetMsg_Sv_WeaponPickup *pMsg = (CNetMsg_Sv_WeaponPickup *)pRawMsg;
		if(g_Config.m_ClAutoswitchWeapons)
			m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = pMsg->m_Weapon + 1;
		// We don't really know ammo count, until we'll switch to that weapon, but any non-zero count will suffice here
		m_aAmmoCount[std::max(0, pMsg->m_Weapon % NUM_WEAPONS)] = 10;
	}
}

int CControls::SnapInput(int *pData)
{
	// update player state
	//
	// Null: hiding the bubble has to happen HERE and not further down, because the
	// flag is not merely reported - it is the switch this whole function turns on.
	// Everything below asks whether PLAYING is set: the change detection reads the
	// flags a few lines from here, and the branch under it freezes the input and
	// returns early for anything that is not PLAYING. So an override applied at the
	// bottom, where every other Null override lives, is applied to a packet that
	// left several dozen lines ago.
	//
	// Claiming to be playing is also what produces the side effect: the input is no
	// longer frozen, so the tee carries on doing whatever it was doing while its
	// player types. That is the honest consequence of the request rather than a
	// bonus, and it is written on the setting.
	// Hiding the bubble is a paid feature; without it the setting does nothing, so the
	// flag is set as normal and the bubble shows. The runtime half of the menu lock.
	const bool HideBubble = g_Config.m_NullHideChatBubble && GameClient()->m_NullAuth.Feature(CNullAuth::FEATURE_HIDE_CHAT);
	if(GameClient()->m_Chat.IsActive() && !HideBubble)
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_CHATTING;
	// "Keep playing while the menu is open" is Plus. Compiled out of the Free build: the
	// term is false at compile time, so the tee always flags IN_MENU there whatever the
	// config says, and there is no branch to patch.
	else if(GameClient()->m_Menus.IsActive() && !(g_Config.m_NullPlayInMenu &&
#if NULL_BUILD_MENUPLAY
			   GameClient()->m_NullAuth.Feature(CNullAuth::FEATURE_MISC_MENUPLAY)
#else
			   false
#endif
			   ))
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_IN_MENU;
	else
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_PLAYING;

	if(GameClient()->m_Scoreboard.IsActive())
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_SCOREBOARD;

	if(Client()->ServerCapAnyPlayerFlag() && GameClient()->m_Controls.m_aShowHookColl[g_Config.m_ClDummy])
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_AIM;

	if(Client()->ServerCapAnyPlayerFlag() && GameClient()->m_Camera.CamType() == CCamera::CAMTYPE_SPEC)
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_SPEC_CAM;

	switch(m_aMouseInputType[g_Config.m_ClDummy])
	{
	case CControls::EMouseInputType::AUTOMATED:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_ABSOLUTE;
		break;
	case CControls::EMouseInputType::ABSOLUTE:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_ABSOLUTE | PLAYERFLAG_INPUT_MANUAL;
		break;
	case CControls::EMouseInputType::RELATIVE:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_MANUAL;
		break;
	}

	// Null: what the player was actually holding before fly mode or god mode had
	// their say, so it can be put back once the packet has been taken.
	CNetObj_PlayerInput NullPlayerInput;
	bool NullOverrode = false;
	bool NullSpectating = false;
	bool NullFakeAimSend = false;

	bool Send = m_aLastData[g_Config.m_ClDummy].m_PlayerFlags != m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;

	m_aLastData[g_Config.m_ClDummy].m_PlayerFlags = m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;

	// we freeze the input if chat or menu is activated
	if(!(m_aInputData[g_Config.m_ClDummy].m_PlayerFlags & PLAYERFLAG_PLAYING))
	{
		if(!GameClient()->m_GameInfo.m_BugDDRaceInput)
			ResetInput(g_Config.m_ClDummy);

		mem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));

		// set the target anyway though so that we can keep seeing our surroundings,
		// even if chat or menu are activated
		m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)m_aMousePos[g_Config.m_ClDummy].x;
		m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)m_aMousePos[g_Config.m_ClDummy].y;

		// send once a second just to be sure
		Send = Send || time_get() > m_LastSendTime + time_freq();
	}
	else
	{
		m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)m_aMousePos[g_Config.m_ClDummy].x;
		m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)m_aMousePos[g_Config.m_ClDummy].y;

		if(g_Config.m_ClSubTickAiming && m_aMousePosOnAction[g_Config.m_ClDummy] != vec2(0.0f, 0.0f))
		{
			m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)m_aMousePosOnAction[g_Config.m_ClDummy].x;
			m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)m_aMousePosOnAction[g_Config.m_ClDummy].y;
			m_aMousePosOnAction[g_Config.m_ClDummy] = vec2(0.0f, 0.0f);
		}

		if(!m_aInputData[g_Config.m_ClDummy].m_TargetX && !m_aInputData[g_Config.m_ClDummy].m_TargetY)
		{
			m_aInputData[g_Config.m_ClDummy].m_TargetX = 1;
			m_aMousePos[g_Config.m_ClDummy].x = 1;
		}

		// set direction
		m_aInputData[g_Config.m_ClDummy].m_Direction = 0;
		if(m_aInputDirectionLeft[g_Config.m_ClDummy] && !m_aInputDirectionRight[g_Config.m_ClDummy])
			m_aInputData[g_Config.m_ClDummy].m_Direction = -1;
		if(!m_aInputDirectionLeft[g_Config.m_ClDummy] && m_aInputDirectionRight[g_Config.m_ClDummy])
			m_aInputData[g_Config.m_ClDummy].m_Direction = 1;

		// dummy copy moves
		if(g_Config.m_ClDummyCopyMoves)
		{
			CNetObj_PlayerInput *pDummyInput = &GameClient()->m_DummyInput;

			// Don't copy any input to dummy when spectating others
			if(!GameClient()->m_Snap.m_SpecInfo.m_Active || GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
			{
				pDummyInput->m_Direction = m_aInputData[g_Config.m_ClDummy].m_Direction;
				pDummyInput->m_Hook = m_aInputData[g_Config.m_ClDummy].m_Hook;
				pDummyInput->m_Jump = m_aInputData[g_Config.m_ClDummy].m_Jump;
				pDummyInput->m_PlayerFlags = m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;
				pDummyInput->m_TargetX = m_aInputData[g_Config.m_ClDummy].m_TargetX;
				pDummyInput->m_TargetY = m_aInputData[g_Config.m_ClDummy].m_TargetY;
				pDummyInput->m_WantedWeapon = m_aInputData[g_Config.m_ClDummy].m_WantedWeapon;

				if(!g_Config.m_ClDummyControl)
					pDummyInput->m_Fire += m_aInputData[g_Config.m_ClDummy].m_Fire - m_aLastData[g_Config.m_ClDummy].m_Fire;

				pDummyInput->m_NextWeapon += m_aInputData[g_Config.m_ClDummy].m_NextWeapon - m_aLastData[g_Config.m_ClDummy].m_NextWeapon;
				pDummyInput->m_PrevWeapon += m_aInputData[g_Config.m_ClDummy].m_PrevWeapon - m_aLastData[g_Config.m_ClDummy].m_PrevWeapon;
			}

			m_aInputData[!g_Config.m_ClDummy] = *pDummyInput;
		}

		if(g_Config.m_ClDummyControl)
		{
			CNetObj_PlayerInput *pDummyInput = &GameClient()->m_DummyInput;
			pDummyInput->m_Jump = g_Config.m_ClDummyJump;

			if(g_Config.m_ClDummyFire)
				pDummyInput->m_Fire = g_Config.m_ClDummyFire;
			else if((pDummyInput->m_Fire & 1) != 0)
				pDummyInput->m_Fire++;

			pDummyInput->m_Hook = g_Config.m_ClDummyHook;
			m_aInputData[!g_Config.m_ClDummy] = *pDummyInput;
		}

		// stress testing
		if(g_Config.m_DbgStress)
		{
			float t = Client()->LocalTime();
			mem_zero(&m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));

			m_aInputData[g_Config.m_ClDummy].m_Direction = ((int)t / 2) & 1;
			m_aInputData[g_Config.m_ClDummy].m_Jump = ((int)t);
			m_aInputData[g_Config.m_ClDummy].m_Fire = ((int)(t * 10));
			m_aInputData[g_Config.m_ClDummy].m_Hook = ((int)(t * 2)) & 1;
			m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = ((int)t) % NUM_WEAPONS;
			m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)(std::sin(t * 3) * 100.0f);
			m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)(std::cos(t * 3) * 100.0f);
		}

		// Null: fly mode and god mode get the final say on the input that is
		// about to be sent. They have to run here, after subtick aiming and the
		// direction have been folded in, so they see exactly what the server
		// would have seen, and before the checks below so an override always
		// forces a send. Neither does any real work at this point; both decided
		// what to send earlier, off the send path.
		//
		// Fly mode wins when it is on: it is holding a position the player asked
		// for, and god mode second-guessing that would fight it.
		//
		// The keys they touch are put back afterwards, and that is not tidiness.
		// +hook and +jump are bound straight to these fields (see OnConsoleInit),
		// so the fields ARE the key state: set on the way down, cleared on the way
		// up, and never rebuilt from anything. Write a 1 into m_Hook here and no key
		// was pressed, so no release will ever follow and it stays 1 forever - one
		// rescue hook and the tee is welded to the ceiling with the player unable to
		// do a thing about it. m_Direction escapes only because it is rebuilt from
		// the direction key states every tick, a few lines above.
		//
		// Restored after the packet is taken, so the override still reaches the
		// server and only the client's own record of what the player is holding is
		// left alone. m_Fire is deliberately not restored: it is a counter, the
		// server reads the difference between inputs, and a step undone here would
		// be read as a second press.
		//
		// The order below is the whole of how these things get along, so it is
		// written down rather than left to whoever edits last. Several of them want
		// the same five fields; what decides the outcome is who writes them last.
		//
		//   1. the player's keys, subtick aim and direction        (above)
		//   2. fly mode or god mode                                 survival
		//   3. the small helpers                                    fire, hook, flags
		//
		// Survival goes first and everything after it is told so, because it is the
		// only one of these with the real physics behind its answer. A convenience
		// that contradicts it is a convenience overruling a rollout.
		// And none of it runs while spectating, which is not tidiness - it is a
		// THIRD use of the aim that this pipeline did not know about.
		//
		// The rule fake aim is built on is that the server reads the crosshair for
		// exactly two things: where a rope is thrown and where a shot goes, so on any
		// tick doing neither the angle is free. That is true while you are playing
		// and false the moment you are not. CPlayer::OnDirectInput takes a
		// spectator's aim as their VIEW POSITION, and CEntity::NetworkClipped then
		// culls every entity more than about a screen away from it - so a lying aim
		// while spectating does not lie about an angle, it moves the server's idea of
		// where you are looking, and the room empties and refills as it swings.
		//
		// That is the whole of "people disappear and come back when I spectate or
		// pause". Everything below is about driving a tee, and while spectating there
		// is no tee to drive, so the gate is the whole block rather than a check
		// added to each of them.
		NullSpectating = GameClient()->m_Snap.m_SpecInfo.m_Active;
		if(!NullSpectating)
		{
		NullOverrode = true;
		NullPlayerInput = m_aInputData[g_Config.m_ClDummy];

		// Serial killer goes FIRST, and above the line rather than below it.
		//
		// Everything else in this block edits an input on its way out. This one
		// replaces the hands: what it writes is what the tee is doing, and from the
		// next line onwards there is deliberately no way to tell it apart from
		// somebody holding the keys. That is the whole of its safety story - god
		// mode watches it with the same window, refuses keys out of it with the same
		// veto table, and overrules it with the same rescue search, so nothing here
		// needed a survival rule of its own and nothing here can weaken one.
		//
		// The player's own input is what gets restored at the bottom, which is right:
		// these fields are the live key state, and the keys really are wherever the
		// player left them.
		// A TAS being lined up or played back is authoritative: nothing else may edit the input, or
		// the recorded run is fought by the very survival and combat features it was built to make
		// unnecessary. They stand down here and the TAS override at the bottom drives the tee alone.
		const bool NullReplaying = GameClient()->m_NullTas.Replaying();

		const bool HandsOff = !NullReplaying && GameClient()->m_FlyMode.HandsOffActive();
		if(HandsOff)
			GameClient()->m_FlyMode.ApplyHandsOff(&m_aInputData[g_Config.m_ClDummy]);
		if(!NullReplaying)
			GameClient()->m_NullSerial.Apply(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy);

		const int NullFireBefore = m_aInputData[g_Config.m_ClDummy].m_Fire;
		if(!NullReplaying)
		{
			if(!HandsOff && GameClient()->m_FlyMode.IsActive())
				GameClient()->m_FlyMode.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy);
			else
				GameClient()->m_GodMode.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy);
			if(HandsOff)
				GameClient()->m_GodMode.FilterAutonomousJump(&m_aInputData[g_Config.m_ClDummy]);
		}

		// Read off the bytes rather than asked of the component, so it describes
		// what really happened to this input rather than what somebody meant.
		const bool NullSurvivalWrote =
			m_aInputData[g_Config.m_ClDummy].m_Direction != NullPlayerInput.m_Direction ||
			m_aInputData[g_Config.m_ClDummy].m_Jump != NullPlayerInput.m_Jump ||
			m_aInputData[g_Config.m_ClDummy].m_Hook != NullPlayerInput.m_Hook ||
			m_aInputData[g_Config.m_ClDummy].m_TargetX != NullPlayerInput.m_TargetX ||
			m_aInputData[g_Config.m_ClDummy].m_TargetY != NullPlayerInput.m_TargetY;
		const bool NullSurvivalFired = m_aInputData[g_Config.m_ClDummy].m_Fire != NullFireBefore;
		// A finer flag: did survival touch the AIM (the target or the rope)? A rescue that only
		// repositions writes movement without aiming, and a convenience that needs to point the
		// aim (auto grenade) may safely take that tick - it is not fighting anything.
		const bool NullSurvivalAimed =
			m_aInputData[g_Config.m_ClDummy].m_Hook != NullPlayerInput.m_Hook ||
			m_aInputData[g_Config.m_ClDummy].m_TargetX != NullPlayerInput.m_TargetX ||
			m_aInputData[g_Config.m_ClDummy].m_TargetY != NullPlayerInput.m_TargetY;

		// Before the conveniences, so a deliberate choice of target beats a general
		// one: auto rehook is aimed at one named person it just lost, and that is a
		// stronger claim on the rope than "whoever is nearest". (All skipped while a TAS replays.)
		if(!NullReplaying && !HandsOff)
		{
			GameClient()->m_NullAimbot.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy,
				NullSurvivalWrote);

			GameClient()->m_NullMisc.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy,
				NullSurvivalWrote, NullSurvivalFired);

			// Auto hammer and quick stop. After the aim helpers so its swing aim wins for the
			// one weapon it drives, and it stands down on any tick survival steered or fired.
			GameClient()->m_NullCombat.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy,
				NullSurvivalWrote, NullSurvivalFired, NullSurvivalAimed, NullPlayerInput.m_Hook != 0);
		}

		// Last of all, and it has to be last.
		//
		// Everything above may write the aim and mean it - a rescue hook goes where
		// god mode decided, a rehook goes at the person it lost - and this decides
		// whether the aim finally leaving the machine is the one that was meant. It
		// can only answer that about the finished input, so it reads the hook and the
		// fire counter as they now stand and stands down if either is live.
		NullFakeAimSend = !NullReplaying && !HandsOff && GameClient()->m_NullFakeAim.OverrideInput(
			&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy, NullSurvivalFired);

		// After everything else, because a TAS is authoritative: while it records it reads
		// the finished input, and while it plays it overwrites the finished input with the
		// recorded one, so nothing above quietly edits a replay on its way out.
		GameClient()->m_NullTas.OverrideInput(&m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy);

		// And the finished article, handed to the recording before anybody puts
		// anything back.
		//
		// It has to be taken here rather than read off the fields afterwards, for the
		// reason spelled out at the bottom of this function: those fields are the live
		// key state and the player's keys are restored into them once the packet has
		// been built. Read a line later, every recording of a bot fight would show an
		// idle keyboard - the same bug that once had god mode watching nothing at all.
		//
		// A copy and nothing else. This call sits between the timestamp and the send.
		GameClient()->m_NullAutopsy.Sent(m_aInputData[g_Config.m_ClDummy], g_Config.m_ClDummy,
			NullSurvivalWrote, NullSurvivalFired);
		} // !NullSpectating

		// check if we need to send input
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Direction != m_aLastData[g_Config.m_ClDummy].m_Direction;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Jump != m_aLastData[g_Config.m_ClDummy].m_Jump;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Fire != m_aLastData[g_Config.m_ClDummy].m_Fire;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Hook != m_aLastData[g_Config.m_ClDummy].m_Hook;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_WantedWeapon != m_aLastData[g_Config.m_ClDummy].m_WantedWeapon;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_NextWeapon != m_aLastData[g_Config.m_ClDummy].m_NextWeapon;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_PrevWeapon != m_aLastData[g_Config.m_ClDummy].m_PrevWeapon;
		Send = Send || time_get() > m_LastSendTime + time_freq() / 25; // send at least 25 Hz
		// The aim is not one of the fields above, and deliberately so: it changes
		// every time the mouse moves and sending on that alone would be a packet a
		// frame. A turning fake aim is the one case where the aim IS the message, so
		// it says so itself rather than the test being loosened for everybody.
		Send = Send || NullFakeAimSend;
		Send = Send || (GameClient()->m_Snap.m_pLocalCharacter && GameClient()->m_Snap.m_pLocalCharacter->m_Weapon == WEAPON_NINJA && (m_aInputData[g_Config.m_ClDummy].m_Direction || m_aInputData[g_Config.m_ClDummy].m_Jump || m_aInputData[g_Config.m_ClDummy].m_Hook));
	}

	// copy and return size
	//
	// m_aLastData keeps the overridden values on purpose: it is the record of what
	// was last sent, and the change detection above has to compare against that.
	// It is also what makes the release travel - the tick god mode stops holding a
	// hook, the restored 0 differs from the 1 in here and an input goes out saying
	// so.
	m_aLastData[g_Config.m_ClDummy] = m_aInputData[g_Config.m_ClDummy];

	int Size = 0;
	if(Send)
	{
		m_LastSendTime = time_get();
		mem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));
		Size = sizeof(m_aInputData[0]);
	}

	// Null: give the player back the keys they were holding, now that the packet
	// carrying the override has been taken.
	if(NullOverrode)
	{
		m_aInputData[g_Config.m_ClDummy].m_Direction = NullPlayerInput.m_Direction;
		m_aInputData[g_Config.m_ClDummy].m_Jump = NullPlayerInput.m_Jump;
		m_aInputData[g_Config.m_ClDummy].m_Hook = NullPlayerInput.m_Hook;
		m_aInputData[g_Config.m_ClDummy].m_TargetX = NullPlayerInput.m_TargetX;
		m_aInputData[g_Config.m_ClDummy].m_TargetY = NullPlayerInput.m_TargetY;

		// The chat flag with them, for the same reason. It is set from the chat
		// component's state every tick, so leaving a cleared one behind would be
		// this client telling itself the player had stopped typing.
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = NullPlayerInput.m_PlayerFlags;
	}

	return Size;
}

void CControls::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	if(g_Config.m_ClAutoswitchWeaponsOutOfAmmo && !GameClient()->m_GameInfo.m_UnlimitedAmmo && GameClient()->m_Snap.m_pLocalCharacter)
	{
		// Keep track of ammo count, we know weapon ammo only when we switch to that weapon, this is tracked on server and protocol does not track that
		m_aAmmoCount[std::max(0, GameClient()->m_Snap.m_pLocalCharacter->m_Weapon % NUM_WEAPONS)] = GameClient()->m_Snap.m_pLocalCharacter->m_AmmoCount;
		// Autoswitch weapon if we're out of ammo
		if(m_aInputData[g_Config.m_ClDummy].m_Fire % 2 != 0 &&
			GameClient()->m_Snap.m_pLocalCharacter->m_AmmoCount == 0 &&
			GameClient()->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_HAMMER &&
			GameClient()->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_NINJA)
		{
			int Weapon;
			for(Weapon = WEAPON_LASER; Weapon > WEAPON_GUN; Weapon--)
			{
				if(Weapon == GameClient()->m_Snap.m_pLocalCharacter->m_Weapon)
					continue;
				if(m_aAmmoCount[Weapon] > 0)
					break;
			}
			if(Weapon != GameClient()->m_Snap.m_pLocalCharacter->m_Weapon)
				m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = Weapon + 1;
		}
	}

	// update target pos
	if(GameClient()->m_Snap.m_pGameInfoObj && !GameClient()->m_Snap.m_SpecInfo.m_Active)
	{
		// make sure to compensate for smooth dyncam to ensure the cursor stays still in world space if zoomed
		vec2 DyncamOffsetDelta = GameClient()->m_Camera.m_DyncamTargetCameraOffset - GameClient()->m_Camera.m_aDyncamCurrentCameraOffset[g_Config.m_ClDummy];
		float Zoom = GameClient()->m_Camera.m_Zoom;
		m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_LocalCharacterPos + m_aMousePos[g_Config.m_ClDummy] - DyncamOffsetDelta + DyncamOffsetDelta / Zoom;
	}
	else if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_UsePosition)
	{
		m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_Snap.m_SpecInfo.m_Position + m_aMousePos[g_Config.m_ClDummy];
	}
	else
	{
		m_aTargetPos[g_Config.m_ClDummy] = m_aMousePos[g_Config.m_ClDummy];
	}
}

bool CControls::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(GameClient()->IsWorldPaused())
		return false;

	if(CursorType == IInput::CURSOR_JOYSTICK && g_Config.m_InpControllerAbsolute && GameClient()->m_Snap.m_pGameInfoObj && !GameClient()->m_Snap.m_SpecInfo.m_Active)
	{
		vec2 AbsoluteDirection;
		if(Input()->GetActiveJoystick()->Absolute(&AbsoluteDirection.x, &AbsoluteDirection.y))
		{
			m_aMousePos[g_Config.m_ClDummy] = AbsoluteDirection * GetMaxMouseDistance();
			GameClient()->m_Controls.m_aMouseInputType[g_Config.m_ClDummy] = CControls::EMouseInputType::ABSOLUTE;
		}
		return true;
	}

	float Factor = 1.0f;
	if(g_Config.m_ClDyncam && g_Config.m_ClDyncamMousesens)
	{
		Factor = g_Config.m_ClDyncamMousesens / 100.0f;
	}
	else
	{
		switch(CursorType)
		{
		case IInput::CURSOR_MOUSE:
			Factor = g_Config.m_InpMousesens / 100.0f;
			break;
		case IInput::CURSOR_JOYSTICK:
			Factor = g_Config.m_InpControllerSens / 100.0f;
			break;
		default:
			dbg_assert_failed("CControls::OnCursorMove CursorType %d", (int)CursorType);
		}
	}

	if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
		Factor *= GameClient()->m_Camera.m_Zoom;

	m_aMousePos[g_Config.m_ClDummy] += vec2(x, y) * Factor;
	GameClient()->m_Controls.m_aMouseInputType[g_Config.m_ClDummy] = CControls::EMouseInputType::RELATIVE;
	ClampMousePos();
	return true;
}

void CControls::ClampMousePos()
{
	if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
	{
		m_aMousePos[g_Config.m_ClDummy].x = std::clamp(m_aMousePos[g_Config.m_ClDummy].x, -201.0f * 32, (Collision()->GetWidth() + 201.0f) * 32.0f);
		m_aMousePos[g_Config.m_ClDummy].y = std::clamp(m_aMousePos[g_Config.m_ClDummy].y, -201.0f * 32, (Collision()->GetHeight() + 201.0f) * 32.0f);
	}
	else
	{
		const float MouseMin = GetMinMouseDistance();
		const float MouseMax = GetMaxMouseDistance();

		float MouseDistance = length(m_aMousePos[g_Config.m_ClDummy]);
		if(MouseDistance < 0.001f)
		{
			m_aMousePos[g_Config.m_ClDummy].x = 0.001f;
			m_aMousePos[g_Config.m_ClDummy].y = 0;
			MouseDistance = 0.001f;
		}
		if(MouseDistance < MouseMin)
			m_aMousePos[g_Config.m_ClDummy] = normalize_pre_length(m_aMousePos[g_Config.m_ClDummy], MouseDistance) * MouseMin;
		MouseDistance = length(m_aMousePos[g_Config.m_ClDummy]);
		if(MouseDistance > MouseMax)
			m_aMousePos[g_Config.m_ClDummy] = normalize_pre_length(m_aMousePos[g_Config.m_ClDummy], MouseDistance) * MouseMax;
	}
}

float CControls::GetMinMouseDistance() const
{
	return g_Config.m_ClDyncam ? g_Config.m_ClDyncamMinDistance : g_Config.m_ClMouseMinDistance;
}

float CControls::GetMaxMouseDistance() const
{
	float CameraMaxDistance = 200.0f;
	float FollowFactor = (g_Config.m_ClDyncam ? g_Config.m_ClDyncamFollowFactor : g_Config.m_ClMouseFollowfactor) / 100.0f;
	float DeadZone = g_Config.m_ClDyncam ? g_Config.m_ClDyncamDeadzone : g_Config.m_ClMouseDeadzone;
	float MaxDistance = g_Config.m_ClDyncam ? g_Config.m_ClDyncamMaxDistance : g_Config.m_ClMouseMaxDistance;
	return std::min(FollowFactor != 0.0f ? CameraMaxDistance / FollowFactor + DeadZone : MaxDistance, MaxDistance);
}
