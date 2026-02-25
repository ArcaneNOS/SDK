#pragma once
#include "../../Manager.h"
#include "InteractionConfig.h"

class InteractionManager : public Manager<InteractionManagerConfig>
{
public:
	[[nodiscard]] explicit InteractionManager(const InteractionManagerConfig& Config) noexcept;

private:
	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;
};
