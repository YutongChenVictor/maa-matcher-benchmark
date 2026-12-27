#include "AsstCaller.h"
#include "Common/AsstMsg.h"
#include "Common/AsstTypes.h"
#include "Config/ResourceLoader.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

struct TaskResult
{
    int status = 0;
    double elapsed_ms = 0.0;
};

struct CallbackState
{
    std::mutex mutex;
    Clock::time_point task_start;
    std::vector<TaskResult> results;
    std::atomic_bool all_completed = false;
};

void callback(AsstMsgId msg_id, const char*, void* custom_arg)
{
    auto& state = *static_cast<CallbackState*>(custom_arg);
    const auto msg = static_cast<asst::AsstMsg>(msg_id);
    if (msg == asst::AsstMsg::AllTasksCompleted) {
        state.all_completed = true;
        return;
    }

    std::lock_guard lock(state.mutex);
    if (msg == asst::AsstMsg::TaskChainStart) {
        state.task_start = Clock::now();
        return;
    }
    if (msg == asst::AsstMsg::TaskChainCompleted || msg == asst::AsstMsg::TaskChainError ||
        msg == asst::AsstMsg::TaskChainStopped) {
        state.results.push_back(
            TaskResult {
                .status = msg_id,
                .elapsed_ms = std::chrono::duration<double, std::milli>(Clock::now() - state.task_start).count(),
            });
    }
}

int main(int argc, char** argv)
{
    if (argc != 9) {
        std::cerr << "usage: actual_task_benchmark <maa-repo> <connection-overlay|-> <user-dir> <adb-path> <address> "
                     "<config-name> <task> <repeat>\n";
        return 2;
    }

    const std::filesystem::path repo = argv[1];
    const std::filesystem::path overlay = argv[2];
    const std::filesystem::path user_dir = argv[3];
    const std::string adb_path = argv[4];
    const std::string address = argv[5];
    const std::string config_name = argv[6];
    const std::string task = argv[7];
    const int repeat = std::clamp(std::stoi(argv[8]), 1, 20);
    std::filesystem::create_directories(user_dir);

    AsstSetUserDir(user_dir.string().c_str());
    if (!AsstLoadResource(repo.string().c_str()) || (overlay != "-" && !AsstLoadResource(overlay.string().c_str()))) {
        std::cerr << "resource load failed\n";
        return 1;
    }

    CallbackState state;
    AsstHandle handle = AsstCreateEx(callback, &state);
    if (!handle) {
        std::cerr << "create failed\n";
        return 1;
    }

    AsstSetInstanceOption(handle, static_cast<AsstInstanceOptionKey>(asst::InstanceOptionKey::TouchMode), "adb");
    AsstSetInstanceOption(handle, static_cast<AsstInstanceOptionKey>(asst::InstanceOptionKey::KillAdbOnExit), "0");
    AsstAsyncConnect(handle, adb_path.c_str(), address.c_str(), config_name.c_str(), true);
    if (!AsstConnected(handle)) {
        std::cerr << "connect failed\n";
        AsstDestroy(handle);
        asst::ResourceLoader::get_instance().cancel();
        return 1;
    }

    const std::string params = nlohmann::json { { "task_names", nlohmann::json::array({ task }) } }.dump();
    for (int i = 0; i < repeat; ++i) {
        if (AsstAppendTask(handle, "Custom", params.c_str()) <= 0) {
            std::cerr << "append task failed\n";
            AsstDestroy(handle);
            asst::ResourceLoader::get_instance().cancel();
            return 1;
        }
    }

    const auto total_start = Clock::now();
    if (!AsstStart(handle)) {
        std::cerr << "start failed\n";
        AsstDestroy(handle);
        asst::ResourceLoader::get_instance().cancel();
        return 1;
    }

    const auto deadline = Clock::now() + std::chrono::minutes(5);
    while (!state.all_completed && AsstRunning(handle) && Clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!state.all_completed) {
        std::cerr << "task timeout\n";
        AsstStop(handle);
    }
    const double total_ms = std::chrono::duration<double, std::milli>(Clock::now() - total_start).count();

    std::vector<TaskResult> results;
    {
        std::lock_guard lock(state.mutex);
        results = state.results;
    }
    std::cout << std::fixed << std::setprecision(3);
    for (size_t i = 0; i < results.size(); ++i) {
        std::cout << "TASK_RESULT index=" << i << " status=" << results[i].status
                  << " elapsed_ms=" << results[i].elapsed_ms << '\n';
    }
    std::cout << "SUMMARY task=" << task << " repeat=" << repeat << " completed=" << results.size()
              << " total_ms=" << total_ms << '\n';

    if (AsstRunning(handle)) {
        AsstStop(handle);
    }
    AsstDestroy(handle);
    asst::ResourceLoader::get_instance().cancel();
    return results.size() == static_cast<size_t>(repeat) &&
                   std::ranges::all_of(
                       results,
                       [](const auto& result) {
                           return result.status == static_cast<int>(asst::AsstMsg::TaskChainCompleted);
                       })
               ? 0
               : 1;
}
