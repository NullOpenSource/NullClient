#ifndef GAME_CLIENT_NULL_ML_ROUTE_H
#define GAME_CLIENT_NULL_ML_ROUTE_H
#include <game/collision.h>
#include <game/mapitems.h>
#include <base/vmath.h>
#include <algorithm>
#include <limits>
#include <vector>

// Static geometric guidance, shared by a task's lanes. It does not certify
// jump/hook reachability, switches or teleport routes. Build in bounded chunks.
class CNullMlRoute
{
 const CCollision *m_Collision;
 vec2 m_Goal;
 int m_Width, m_Height, m_Scan = 0, m_Head = 0, m_Root = -1;
 bool m_Ready = false;
 std::vector<unsigned char> m_Open;
 std::vector<int> m_Distance, m_Next, m_Queue;
 vec2 Center(int I) const { return vec2((I%m_Width)*32+16,(I/m_Width)*32+16); }
 bool Inside(vec2 P) const { return P.x >= 14 && P.y >= 14 && P.x < m_Width*32-14 && P.y < m_Height*32-14; }
 bool Safe(vec2 P) const {
  if(!Inside(P) || m_Collision->TestBox(P,vec2(28,28))) return false;
  for(float Y : {-14.0f,0.0f,14.0f}) for(float X : {-14.0f,0.0f,14.0f}) {
   const int I = m_Collision->GetMapIndex(P+vec2(X,Y));
   if(m_Collision->GetTileIndex(I) == TILE_DEATH || m_Collision->GetFrontTileIndex(I) == TILE_DEATH) return false;
  }
  return true;
 }
 int Anchor(vec2 P) const {
  if(!m_Ready || m_Distance.empty() || !Inside(P)) return -1;
  const int X = (int)(P.x/32), Y = (int)(P.y/32);
  int Best = -1; float Score = std::numeric_limits<float>::max();
  for(int Dy = -1; Dy <= 1; ++Dy) for(int Dx = -1; Dx <= 1; ++Dx) {
   const int Nx = X+Dx, Ny = Y+Dy;
   if(Nx < 0 || Ny < 0 || Nx >= m_Width || Ny >= m_Height) continue;
   const int I = Ny*m_Width+Nx;
   if(m_Distance[I] < 0) continue;
   const float S = m_Distance[I]*32.0f+distance(P,Center(I));
   if(S < Score && Clear(P,Center(I))) { Score = S; Best = I; }
  }
  return Best;
 }
public:
 CNullMlRoute(const CCollision *C, vec2 Goal) : m_Collision(C), m_Goal(Goal), m_Width(C->GetWidth()), m_Height(C->GetHeight()) {
  const int64_t Count = (int64_t)m_Width*m_Height;
  if(Count <= 0 || Count > 1048576) { m_Ready = true; return; }
  m_Open.resize((size_t)Count); m_Distance.assign((size_t)Count,-1); m_Next.assign((size_t)Count,-1);
 }
 bool Matches(const CCollision *C, vec2 Goal) const { return m_Collision == C && m_Goal == Goal; }
 bool Ready() const { return m_Ready; }
 bool Clear(vec2 A, vec2 B) const {
  const float Length = distance(A,B);
  if(Length > 512) return false;
  const int Steps = std::max(1,(int)std::ceil(Length/4));
  for(int i = 0; i <= Steps; ++i) if(!Safe(A+(B-A)*(i/(float)Steps))) return false;
  return true;
 }
 void Build(int Budget = 64) {
  if(m_Ready) return;
  while(Budget-- > 0) {
   if(m_Scan < (int)m_Open.size()) {
    const int I = m_Scan++; m_Open[I] = Safe(Center(I));
    continue;
   }
   if(m_Root < 0) {
    float Nearest = std::numeric_limits<float>::max();
    const int X = (int)(m_Goal.x/32), Y = (int)(m_Goal.y/32);
    for(int Dy = -1; Dy <= 1; ++Dy) for(int Dx = -1; Dx <= 1; ++Dx) {
     const int Nx = X+Dx, Ny = Y+Dy;
     if(Nx < 0 || Ny < 0 || Nx >= m_Width || Ny >= m_Height) continue;
     const int I = Ny*m_Width+Nx; const float D = distance(m_Goal,Center(I));
     if(m_Open[I] && D < Nearest && Clear(m_Goal,Center(I))) { Nearest = D; m_Root = I; }
    }
    if(m_Root < 0) { m_Ready = true; return; }
    m_Distance[m_Root] = 0; m_Queue.push_back(m_Root);
   }
   if(m_Head == (int)m_Queue.size()) { m_Ready = true; return; }
   const int I = m_Queue[m_Head++], X = I%m_Width, Y = I/m_Width;
   for(int Offset : {-1,1,-m_Width,m_Width}) {
    if((Offset == -1 && X == 0) || (Offset == 1 && X == m_Width-1) || (Offset == -m_Width && Y == 0) || (Offset == m_Width && Y == m_Height-1)) continue;
    const int N = I+Offset;
    // Axis-aligned adjacent tile centers: both tested body boxes cover the
    // tile types crossed by their sweep; no diagonal corner cutting.
    if(m_Open[N] && m_Distance[N] < 0) {
     m_Distance[N] = m_Distance[I]+1; m_Next[N] = I; m_Queue.push_back(N);
    }
   }
  }
 }
 float Distance(vec2 P) const {
  if(!m_Ready || m_Distance.empty()) return -1;
  if(Clear(P,m_Goal)) return distance(P,m_Goal);
  const int I = Anchor(P);
  return I < 0 ? -1 : m_Distance[I]*32.0f+distance(P,Center(I))+distance(Center(m_Root),m_Goal);
 }
 vec2 Waypoint(vec2 P) const {
  if(!m_Ready) return m_Goal;
  if(m_Distance.empty()) return P;
  if(Clear(P,m_Goal)) return m_Goal;
  int I = Anchor(P);
  if(I < 0) return P;
  vec2 Target = Center(I);
  for(int Step = 0; Step < 8 && m_Next[I] >= 0; ++Step) {
   I = m_Next[I];
   if(!Clear(P,Center(I))) break;
   Target = Center(I);
  }
  return Target;
 }
};
#endif
