#pragma once
#include "SpyHpMpManager/SpyHpMpConfig.h"
#include "IdleManager/IdleConfig.h"
#include "CtrlZManager/CtrlZConfig.h"
#include "LoginLayoutManager/LoginLayoutConfig.h"

struct UIManagerConfig
{
	SpyHpMpManagerConfig SpyHpMpConfig;
	IdleManagerConfig IdleConfig;
	CtrlZManagerConfig CtrlZConfig;
	LoginLayoutManagerConfig LoginLayoutConfig;
};
