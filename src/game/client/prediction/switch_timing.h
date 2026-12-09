#ifndef GAME_CLIENT_PREDICTION_SWITCH_TIMING_H
#define GAME_CLIENT_PREDICTION_SWITCH_TIMING_H
#include <game/gamecore.h>
#include <game/mapitems.h>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define NULL_SWITCH_SSE2 1
#endif

// Preserve every team's state; non-timed entries do not need an end-tick load.
inline void UpdateTimedSwitcher(SSwitchers &Switcher, int Tick)
{
	int Team = 0;
#if defined(NULL_SWITCH_SSE2)
	// Test four types together. Most server switch entries have no active timer;
	// retain the scalar transition for every timed lane, including expired ones.
	const __m128i TimedOpen = _mm_set1_epi32(TILE_SWITCHTIMEDOPEN);
	const __m128i TimedClose = _mm_set1_epi32(TILE_SWITCHTIMEDCLOSE);
	for(; Team + 4 <= NUM_DDRACE_TEAMS; Team += 4)
	{
		const __m128i Types = _mm_loadu_si128(reinterpret_cast<const __m128i *>(&Switcher.m_aType[Team]));
		const int Mask = _mm_movemask_ps(_mm_castsi128_ps(_mm_or_si128(_mm_cmpeq_epi32(Types, TimedOpen), _mm_cmpeq_epi32(Types, TimedClose))));
		if(!Mask)
			continue;
		for(int Lane = 0; Lane < 4; ++Lane)
		{
			if(!(Mask & (1 << Lane)) || Switcher.m_aEndTick[Team + Lane] > Tick)
				continue;
			const int Index = Team + Lane;
			const bool Open = Switcher.m_aType[Index] == TILE_SWITCHTIMEDCLOSE;
			Switcher.m_aStatus[Index] = Open;
			Switcher.m_aEndTick[Index] = 0;
			Switcher.m_aType[Index] = Open ? TILE_SWITCHOPEN : TILE_SWITCHCLOSE;
		}
	}
#endif
	for(; Team < NUM_DDRACE_TEAMS; ++Team)
	{
		const int Type = Switcher.m_aType[Team];
		if(Type != TILE_SWITCHTIMEDOPEN && Type != TILE_SWITCHTIMEDCLOSE)
			continue;
		if(Switcher.m_aEndTick[Team] > Tick)
			continue;
		const bool Open = Type == TILE_SWITCHTIMEDCLOSE;
		Switcher.m_aStatus[Team] = Open;
		Switcher.m_aEndTick[Team] = 0;
		Switcher.m_aType[Team] = Open ? TILE_SWITCHOPEN : TILE_SWITCHCLOSE;
	}
}
#endif
