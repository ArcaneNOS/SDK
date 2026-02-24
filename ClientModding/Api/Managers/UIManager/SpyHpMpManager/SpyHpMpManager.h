#pragma once
#include "../../Manager.h"
#include "SpyHpMpConfig.h"
#include "Spy.h"
class SpyHpMpManager : public Manager<SpyHpMpManagerConfig>
{
public:
	[[nodiscard]] explicit SpyHpMpManager(const SpyHpMpManagerConfig& Config) noexcept;

private:
	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;

	Spy targetSpy;
	std::vector<Spy> groupSpies;
};
