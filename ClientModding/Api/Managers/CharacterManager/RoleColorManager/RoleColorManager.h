#pragma once
#include "../../Manager.h"
#include "../../../../MemoryHelper/TrampolineHook.h"
#include "RoleColorConfig.h"

class RoleColorManager : public Manager<RoleColorManagerConfig>
{
public:
	[[nodiscard]] explicit RoleColorManager(const RoleColorManagerConfig& Config) noexcept;
	~RoleColorManager() noexcept override;
	static void SetArkRank(int rank) noexcept;
	static void ClearArkRank() noexcept;

private:
	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;

	TrampolineHook* playerNameDrawHook{ nullptr };
	TrampolineHook* playerReputationIconDrawHook{ nullptr };
};
