#include "Saturn.h"
#include "Modules/ModuleManager.h"
#include "Net/SatOnline.h"

DEFINE_LOG_CATEGORY(LogSaturn);

class FSaturnModule : public FDefaultGameModuleImpl
{
	/** The project's modules start before those of the engine's plugins, so this comes before anything that could wake up Steam */
	virtual void StartupModule() override { USatOnline::HoldSteam(); }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FSaturnModule, Saturn, "Saturn");
