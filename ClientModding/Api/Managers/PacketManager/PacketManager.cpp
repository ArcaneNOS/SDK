#include "../../../Utils/NetworkCrypto.h" // Must be first — winsock2.h before windows.h
#include "PacketManager.h"
#include "../../Properties/Logical/String.h"
#include "../../../Utils/Split.h"
#include "../../../Utils/Logger.h"
#include "../../../Resolver/AddressBook.h"
#include "../../../MemoryHelper/Patch.h"

namespace
{
	std::function<void(char*)> onS, onR;

	void detourSendFunc()
	{
		char* packet; // Delphi str btw

		__asm
		{
			pushad;
			pushfd;
			mov packet, edx;
		}

		onS(packet);

		__asm
		{
			popfd;
			popad;
		}
	}

	void detourRcvdFunc()
	{
		char* packet;

		__asm
		{
			pushad;
			pushfd;
			mov packet, edx;
		}

		onR(packet);

		__asm
		{
			popfd;
			popad;
		}
	}
}

PacketManager::PacketManager(const PacketManagerConfig& Config) noexcept
	: Manager(Config, "PacketManager")
{}

PacketManager::~PacketManager() noexcept
{
	if (hookSend != nullptr)
	{
		delete hookSend;
		hookSend = nullptr;
	}
	if (hookRecv != nullptr)
	{
		delete hookRecv;
		hookRecv = nullptr;
	}
}

bool PacketManager::initialize() noexcept
{
	lpvSendAddy = (void*)AddressBook::Get().GetRaw(AddressId::Hook_PacketSend);
	if (lpvSendAddy == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("lpvSendAddy = %x", lpvSendAddy);

	lpvRecvAddy = (void*)AddressBook::Get().GetRaw(AddressId::Hook_PacketRecv);
	if (lpvRecvAddy == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("lpvRecvAddy = %x", lpvRecvAddy);

	lpvPacketThis = (void*)AddressBook::Get().GetRaw(AddressId::Hook_PacketThis);
	if (lpvPacketThis == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("lpvPacketThis = %x", lpvPacketThis);

	onS = [this](char* Packet) { onSent(Packet); };
	onR = [this](char* Packet) { onRcvd(Packet); };

	hookSend = new TrampolineHook(lpvSendAddy, detourSendFunc, 6);
	hookRecv = new TrampolineHook(lpvRecvAddy, detourRcvdFunc, 6);

	uintptr_t wsSend = AddressBook::Get().GetRaw(AddressId::Hook_WinsockSend);
	uintptr_t wsRecv = AddressBook::Get().GetRaw(AddressId::Hook_WinsockRecv);
	Logger::Log("wsSend = %x, wsRecv = %x", wsSend, wsRecv);

	if (!wsSend || !wsRecv)
	{
		Logger::Error("Failed to resolve WinsockSend/WinsockRecv patterns");
		return false;
	}

	if (!NetworkCrypto::Initialize(wsSend, wsRecv))
	{
		Logger::Error("Failed to install network crypto hooks");
		return false;
	}

	Logger::Success("Successfully initialized");
	return true;
}

bool PacketManager::unload() noexcept
{
	if (hookSend != nullptr)
	{
		delete hookSend;
		hookSend = nullptr;
	}
	if (hookRecv != nullptr)
	{
		delete hookRecv;
		hookRecv = nullptr;
	}
	return true;
}

void PacketManager::tick() noexcept
{}

void PacketManager::Subscribe(PacketType PacketType, const std::string& PacketHeader, const std::function<void(std::string&)>& Callback)
{
	auto _ = Logger::PushPopModuleName(name);

	rcvd.lock();

	if (PacketType == PacketType::SENT)
	{
		Logger::Log("Subscribing for [SEND] %s", PacketHeader.c_str());
		sentSubscriptions[PacketHeader].push_back(Callback);
	}
	else
	{
		Logger::Log("Subscribing for [RCVD] %s", PacketHeader.c_str());
		rcvdSubscriptions[PacketHeader].push_back(Callback);
	}

	rcvd.unlock();
}

void PacketManager::Unsubscribe(PacketType PacketType, const std::string& PacketHeader)
{
	auto _ = Logger::PushPopModuleName(name);

	rcvd.lock();

	if (PacketType == PacketType::SENT)
	{
		if (sentSubscriptions.find(PacketHeader) != sentSubscriptions.end())
		{
			Logger::Log("Unsubscribing for [SENT] %s", PacketHeader.c_str());
			sentSubscriptions.erase(PacketHeader);
		}
	}
	else
	{
		if (rcvdSubscriptions.find(PacketHeader) != rcvdSubscriptions.end())
		{
			Logger::Log("Unsubscribing for [RCVD] %s", PacketHeader.c_str());
			rcvdSubscriptions.erase(PacketHeader);
		}
	}

	rcvd.unlock();
}

void PacketManager::Send(const std::string& Packet)
{
	String str(Packet.data());
	void* callAddy = lpvSendAddy;
	char* packet = str.get();
	void* packetThis = lpvPacketThis;

	_asm
	{
		MOV EAX, packetThis;
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EDX, packet
		CALL callAddy;
	}
}

void PacketManager::Receive(const std::string& Packet)
{
	String str(Packet.data());
	char* packet = str.get();
	void* callAddy = lpvRecvAddy;
	void* packetThis = lpvPacketThis;

	_asm
	{
		MOV EAX, packetThis;
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EAX, DWORD PTR DS : [EAX]
		MOV EAX, [EAX + 0x34]
		MOV EDX, packet
		CALL callAddy;
	}
}

std::string PacketManager::getPacketHeader(const std::string& Packet)
{
	std::string packet = Packet;
	std::string header = packet.substr(0, packet.find(' ', 0));
	// The header could be "#something^like^that" and we only want "#something"
	if (header.find('#') > -1)
		header = packet.substr(0, packet.find('^', 0));
	return header;
}

void PacketManager::onSent(char* Packet)
{
	std::string packet(Packet);

	std::string header = getPacketHeader(packet);

	std::vector<std::function<void(std::string&)>> callbacks;
	sent.lock();
	auto sentIt = sentSubscriptions.find(header);
	if (sentIt != sentSubscriptions.end())
		callbacks = sentIt->second;
	sent.unlock();

	for (auto& subscriber : callbacks)
		subscriber(packet);
}

void PacketManager::onRcvd(char* Packet)
{
	std::string packet(Packet);

	std::string header = getPacketHeader(packet);

	std::vector<std::function<void(std::string&)>> callbacks;
	rcvd.lock();
	auto rcvdIt = rcvdSubscriptions.find(header);
	if (rcvdIt != rcvdSubscriptions.end())
		callbacks = rcvdIt->second;
	rcvd.unlock();

	for (auto& subscriber : callbacks)
		subscriber(packet);
}
