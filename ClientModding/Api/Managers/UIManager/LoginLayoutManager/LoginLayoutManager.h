#pragma once
#include "../../Manager.h"
#include "LoginLayoutConfig.h"
#include <cstdint>

class LoginLayoutManager : public Manager<LoginLayoutManagerConfig>
{
public:
	[[nodiscard]] explicit LoginLayoutManager(const LoginLayoutManagerConfig& Config) noexcept;

private:
	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;

	[[nodiscard]] bool patchLoginServerSelectLayout(bool verboseLog) noexcept;

private:
	uintptr_t lastPatchedWidget{ 0 };
	int cachedTargetCenterX{ 0 };
};
