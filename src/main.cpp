#include "Baseline.h"
#include "Config.h"
#include "RevertHook.h"
#include "Telemetry.h"

namespace
{
	void InitializeLogging()
	{
		auto path = SKSE::log::log_directory();
		if (!path) {
			return;
		}

		*path /= "ASLPACK_SkyrimSaveFix.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));

		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
	}

	void SKSEMessageHandler(SKSE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}

		switch (a_message->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			SaveFix::Baseline::BuildOnce();
			if (!SaveFix::RevertHook::Install()) {
				logger::error("ASLPACK_SkyrimSaveFix running without active Revert hook.");
			}
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			SaveFix::Telemetry::BeginLoadSession();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			SaveFix::Telemetry::FlushAndSamplePostLoad(a_message->data != nullptr);
			break;
		case SKSE::MessagingInterface::kNewGame:
			logger::info("kNewGame received; keeping process-lifetime baseline intact.");
			break;
		default:
			break;
		}
	}
}

extern "C" DLLEXPORT bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
	InitializeLogging();
	SKSE::Init(a_skse);

	const auto ver = REL::Module::get().version();
	logger::info("ASLPACK_SkyrimSaveFix v0.1.0 loaded on Skyrim {}.{}.{}.{}", ver.major(), ver.minor(), ver.patch(), ver.build());

	SaveFix::SetConfig(SaveFix::Config::Load());

	auto* messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener("SKSE", SKSEMessageHandler)) {
		logger::critical("Failed to register SKSE messaging listener.");
		return false;
	}

	return true;
}
