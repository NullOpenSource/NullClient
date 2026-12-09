#include "auth.h"

#if NULL_OPEN_SOURCE
#include <base/str.h>
#include <engine/client.h>
#include <engine/shared/config.h>
#include <cstdlib>

void CNullAuth::ReportPresence()
{
	if(!g_Config.m_NullUsageStats || Client()->State() == IClient::STATE_QUITTING)
	{
		if(m_pRequest)
			m_pRequest->Abort();
		m_pRequest.reset();
		return;
	}
	if(m_pRequest && m_pRequest->Done())
		m_pRequest.reset();
	const int64_t Now = time_get();
	if(m_pRequest || Now < m_HeartbeatAt)
		return;
	// Failure and throttling use exactly the same backoff: no tight retry loop.
	m_HeartbeatAt = Now + (120 + std::rand() % 31) * time_freq();
	if(str_startswith(g_Config.m_NullAuthEndpoint, "https://") == nullptr)
		return;
	char aUrl[256];
	str_format(aUrl, sizeof(aUrl), "%s/api/client-presence", g_Config.m_NullAuthEndpoint);
	std::shared_ptr<IHttpRequest> Request = HttpPostJson(aUrl, "{\"v\":1,\"playing\":true}");
	Request->Timeout(CTimeout{4000, 12000, 0, 0});
	Request->MaxResponseSize(1024);
	Request->FailOnErrorStatus(false);
	Request->LogProgress(HTTPLOG::NONE);
	Http()->Run(Request);
	m_pRequest = std::move(Request);
}
#endif
