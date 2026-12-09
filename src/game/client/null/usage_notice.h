#ifndef GAME_CLIENT_NULL_USAGE_NOTICE_H
#define GAME_CLIENT_NULL_USAGE_NOTICE_H

#include <algorithm>
#include <string>
#include <utility>

// A UI acknowledgement, never a licence or a network protocol change.
// Keeping the queued request here preserves null versus empty server passwords.
class CNullUsageNotice
{
	bool m_Active = false;
	bool m_Connection = false;
	bool m_Resume = false;
	bool m_HasPassword = false;
	std::string m_Address;
	std::string m_Password;
	void ClearRequest()
	{
		std::fill(m_Password.begin(), m_Password.end(), '\0');
		m_Password.clear();
		m_Address.clear();
		m_HasPassword = false;
	}
public:
	bool Active() const { return m_Active; }
	bool Connection() const { return m_Connection; }
	void Startup(bool AlreadySeen) { if(!AlreadySeen) m_Active = true; }
	bool Defer(const char *pAddress, const char *pPassword)
	{
		if(m_Resume) { m_Resume = false; return false; }
		ClearRequest();
		m_Address = pAddress;
		m_HasPassword = pPassword != nullptr;
		if(pPassword) m_Password = pPassword;
		m_Active = m_Connection = true;
		return true;
	}
	void Cancel() { m_Active = m_Connection = m_Resume = false; ClearRequest(); }
	template<typename TConnect> void Accept(TConnect Connect)
	{
		const bool Resume = m_Connection;
		m_Active = m_Connection = false;
		if(Resume)
		{
			m_Resume = true;
			Connect(m_Address.c_str(), m_HasPassword ? m_Password.c_str() : nullptr);
			m_Resume = false;
		}
		ClearRequest();
	}
};
#endif
