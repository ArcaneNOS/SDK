#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

struct RoleColorManagerConfig
{
	bool Activated{ true };
	std::string ConfigPath{};
	std::unordered_map<uint16_t, uint32_t> AdditionalRoleColors{};
	std::unordered_map<uint16_t, std::string> AdditionalRolePrefixes{};
};
