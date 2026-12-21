#include "ExitGame.h"
#include <RE/Skyrim.h>

namespace RevertFlags {
    namespace {
        void ExitGame() {
            SKSE::log::info("RevertFlags.ExitGame: Exiting game on internal call.");
            spdlog::default_logger()->flush();
            std::quick_exit(EXIT_SUCCESS);
        }
        class MessageBoxExitGameCallback final : public RE::IMessageBoxCallback {
        public:
            void Run(Message) override { ExitGame(); }
        };
    }

    void ShowExitGameMessageBox(const std::string& message) {
        RE::CreateMessage(message.c_str(), new MessageBoxExitGameCallback(), 0, 4, 10, "Exit", nullptr);
    }
};