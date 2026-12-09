/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_ALLOC_H
#define GAME_ALLOC_H

#include <base/dbg.h>
#include <base/mem.h>

#include <cstdlib>
#include <new>

#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#else
#define ASAN_POISON_MEMORY_REGION(addr, size) \
	((void)(addr), (void)(size))
#define ASAN_UNPOISON_MEMORY_REGION(addr, size) \
	((void)(addr), (void)(size))
#endif

#define MACRO_ALLOC_HEAP() \
public: \
	void *operator new(size_t Size) \
	{ \
		void *pObj = malloc(Size); \
		mem_zero(pObj, Size); \
		return pObj; \
	} \
	void operator delete(void *pPtr) \
	{ \
		free(pPtr); \
	} \
\
private:

// ---------------------------------------------------------------------------
// Pooled heap allocation (Null) — a drop-in faster replacement for MACRO_ALLOC_HEAP.
//
// A world copy destroys every entity and constructs a clone of every one, and a
// god-mode search does that several hundred times a tick. With the plain
// malloc/free allocator above, a crowded scene spends its frame budget taking and
// releasing the heap lock and thrashing the cache — one round trip to the system
// allocator per entity per copy — which is exactly the reported FPS drop in a
// fight. This allocator recycles fixed-size blocks from segregated free-lists
// instead: the SAME objects, the SAME lifetimes, the SAME physics — only the trip
// to the system allocator is gone. It hands back zeroed memory, exactly as
// MACRO_ALLOC_HEAP did, so construction is unchanged.
//
// Blocks are kept at the process high-water mark and never returned to the OS,
// which is the right trade for a pool whose peak is a few dozen entities.
//
// The free-lists are PER-THREAD (thread_local), which is what makes the god-mode
// search safe to run across cores. During a parallel search each worker thread
// touches only its own worlds — allocating and freeing only its own entities — so
// each thread only ever touches its own free-list; no two threads share a list at
// the same time. Outside a search only the main thread runs. Teardown is sequential
// on the main thread. So there is never concurrent access to one list, and no lock
// is needed. (Blocks may migrate between per-thread lists over their lifetime — a
// worker's block later freed on the main thread ends up on the main list — which is
// harmless: every block is plain heap memory of a known bucket size, reused in place.)
namespace null_alloc {

constexpr size_t POOL_GRAIN = 64; // block capacities step in 64-byte grains
constexpr int POOL_BUCKETS = 64; // ...up to 64*64 = 4096-byte payloads; larger falls back to malloc
constexpr size_t POOL_HEADER = 16; // block header, sized to keep the payload max_align_t-aligned
constexpr size_t POOL_UNPOOLED = ~(size_t)0; // header marker for a malloc fallback block

// One set of free-list heads PER THREAD. thread_local gives each thread its own,
// so a parallel search never has two threads writing the same list. An inline
// function's thread_local local static is one instance per thread across all TUs.
inline void **PoolFreeLists()
{
	static thread_local void *s_apFree[POOL_BUCKETS] = {};
	return s_apFree;
}

inline void *PoolAlloc(size_t Size)
{
	const size_t Bucket = (Size + POOL_GRAIN - 1) / POOL_GRAIN;
	if(Bucket == 0 || Bucket >= (size_t)POOL_BUCKETS)
	{
		// Too large for the pool: a plain malloc, tagged so Free routes it back to free().
		char *pBase = (char *)malloc(POOL_HEADER + Size);
		*(size_t *)pBase = POOL_UNPOOLED;
		void *pPayload = pBase + POOL_HEADER;
		mem_zero(pPayload, Size);
		return pPayload;
	}

	void **apFree = PoolFreeLists();
	char *pBase;
	if(apFree[Bucket] != nullptr)
	{
		pBase = (char *)apFree[Bucket];
		apFree[Bucket] = *(void **)(pBase + POOL_HEADER); // a free block links the next one in its payload
	}
	else
	{
		pBase = (char *)malloc(POOL_HEADER + Bucket * POOL_GRAIN);
	}
	*(size_t *)pBase = Bucket;
	void *pPayload = pBase + POOL_HEADER;
	mem_zero(pPayload, Size); // match MACRO_ALLOC_HEAP: hand back zeroed memory
	return pPayload;
}

inline void PoolFree(void *pPayload)
{
	if(pPayload == nullptr)
		return;
	char *pBase = (char *)pPayload - POOL_HEADER;
	const size_t Bucket = *(size_t *)pBase;
	if(Bucket == POOL_UNPOOLED)
	{
		free(pBase);
		return;
	}
	void **apFree = PoolFreeLists();
	*(void **)pPayload = apFree[Bucket]; // reuse the freed payload to link the free-list
	apFree[Bucket] = pBase;
}

} // namespace null_alloc

#define MACRO_ALLOC_HEAP_POOL() \
public: \
	void *operator new(size_t Size) \
	{ \
		return null_alloc::PoolAlloc(Size); \
	} \
	void operator delete(void *pPtr) \
	{ \
		null_alloc::PoolFree(pPtr); \
	} \
\
private:

#define MACRO_ALLOC_POOL_ID() \
public: \
	void *operator new(size_t Size, int Id); \
	void operator delete(void *pObj, int Id); \
	void operator delete(void *pObj); /* NOLINT(misc-new-delete-overloads) */ \
\
private:

#if __has_feature(address_sanitizer)
#define MACRO_ALLOC_GET_SIZE(POOLTYPE) ((sizeof(POOLTYPE) + 7) & ~7)
#else
#define MACRO_ALLOC_GET_SIZE(POOLTYPE) (sizeof(POOLTYPE))
#endif

#define MACRO_ALLOC_POOL_ID_IMPL(POOLTYPE, PoolSize) \
	static char gs_PoolData##POOLTYPE[PoolSize][MACRO_ALLOC_GET_SIZE(POOLTYPE)] = {{0}}; \
	static int gs_PoolUsed##POOLTYPE[PoolSize] = {0}; \
	[[maybe_unused]] static int gs_PoolDummy##POOLTYPE = (ASAN_POISON_MEMORY_REGION(gs_PoolData##POOLTYPE, sizeof(gs_PoolData##POOLTYPE)), 0); \
	void *POOLTYPE::operator new(size_t Size, int Id) \
	{ \
		dbg_assert(sizeof(POOLTYPE) >= Size, "size error"); \
		dbg_assert(!gs_PoolUsed##POOLTYPE[Id], "already used"); \
		ASAN_UNPOISON_MEMORY_REGION(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
		gs_PoolUsed##POOLTYPE[Id] = 1; \
		mem_zero(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
		return gs_PoolData##POOLTYPE[Id]; \
	} \
	void POOLTYPE::operator delete(void *pObj, int Id) \
	{ \
		dbg_assert(gs_PoolUsed##POOLTYPE[Id], "not used"); \
		dbg_assert(Id == (POOLTYPE *)pObj - (POOLTYPE *)gs_PoolData##POOLTYPE, "invalid id"); /* NOLINT(bugprone-pointer-arithmetic-on-polymorphic-object) */ \
		gs_PoolUsed##POOLTYPE[Id] = 0; \
		mem_zero(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
		ASAN_POISON_MEMORY_REGION(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
	} \
	void POOLTYPE::operator delete(void *pObj) /* NOLINT(misc-new-delete-overloads) */ \
	{ \
		int Id = (POOLTYPE *)pObj - (POOLTYPE *)gs_PoolData##POOLTYPE; /* NOLINT(bugprone-pointer-arithmetic-on-polymorphic-object) */ \
		dbg_assert(gs_PoolUsed##POOLTYPE[Id], "not used"); \
		gs_PoolUsed##POOLTYPE[Id] = 0; \
		mem_zero(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
		ASAN_POISON_MEMORY_REGION(gs_PoolData##POOLTYPE[Id], sizeof(gs_PoolData##POOLTYPE[Id])); \
	}

#endif
