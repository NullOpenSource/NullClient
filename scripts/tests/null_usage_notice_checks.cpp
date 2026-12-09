#include <game/client/null/usage_notice.h>
#include <cstdio>
#include <cstdlib>
static void Check(bool Value) { if(!Value) std::abort(); }
int main()
{
 CNullUsageNotice N;
 N.Startup(false); Check(N.Active() && !N.Connection());
 N.Accept([](const char *, const char *) { std::abort(); }); Check(!N.Active());
 N.Startup(true); Check(!N.Active());
 for(const char *Password : {static_cast<const char *>(nullptr), "", "secret with spaces"}) {
  Check(N.Defer("server.example:8303", Password));
  Check(N.Active() && N.Connection()); int Calls=0;
  N.Accept([&](const char *Address, const char *Pass) {
   ++Calls; Check(std::string(Address)=="server.example:8303");
   Check((Pass==nullptr)==(Password==nullptr)); if(Pass) Check(std::string(Pass)==Password);
   Check(!N.Defer(Address,Pass)); // exactly one resumed engine Connect call
  });
  Check(Calls==1 && !N.Active());
 }
 Check(N.Defer("first",nullptr));Check(N.Defer("last","value"));
 N.Startup(false); // command-line Connect queued before menu OnInit must survive
 N.Accept([&](const char *Address, const char *Pass) {Check(std::string(Address)=="last" && std::string(Pass)=="value");Check(!N.Defer(Address,Pass));});
 Check(N.Defer("cancelled", "private"));N.Cancel();Check(!N.Active() && !N.Connection());
 Check(N.Defer("next",nullptr));N.Accept([](const char *,const char *) {});
 Check(N.Defer("again",nullptr)); // an unused approval must not leak to the next request
 std::puts("PASS first-launch and every-connection notice, exact request/password preservation, cancellation and one-shot resume");
}
