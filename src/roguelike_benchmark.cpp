#include "AsstCaller.h"
#include "Config/ResourceLoader.h"
#include "Config/TaskData.h"
#include "Config/TemplResource.h"
#include "MaaUtils/NoWarningCV.hpp"
#include "Utils/Logger.hpp"
#include "Vision/Matcher.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

struct Scenario
{
    std::string name;
    int template_index;
};

int main(int argc, char** argv)
{
    if (argc != 4) {
        std::cerr << "usage: roguelike_benchmark <maa-repo> <background-screenshot> <user-dir>\n";
        return 2;
    }
    const std::filesystem::path user_dir = argv[3];
    std::filesystem::create_directories(user_dir);
    AsstSetUserDir(user_dir.string().c_str());
    asst::Logger::level::debug.set_enabled(false);
    asst::Logger::level::trace.set_enabled(false);
    asst::Logger::level::info.set_enabled(false);
    if (!AsstLoadResource(argv[1])) {
        std::cerr << "resource load failed\n";
        return 1;
    }

    cv::Mat background = cv::imread(argv[2], cv::IMREAD_COLOR);
    if (background.empty()) {
        std::cerr << "background load failed\n";
        return 1;
    }
    if (background.size() != cv::Size(1280, 720)) {
        cv::resize(background, background, cv::Size(1280, 720));
    }
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "ENV opencv=" << CV_VERSION << " threads=" << cv::getNumThreads() << '\n';

    const std::vector<std::string> task_names = {
        "Sarkaz@Roguelike@Routing",
        "Sami@Roguelike@CheckCollapsalParadigmsOnStage",
        "Mizuki@Roguelike@LastReward-EnterPoint",
    };
    bool valid = true;
    for (const auto& name : task_names) {
        const auto task = asst::Task.get<asst::MatchTaskInfo>(name);
        if (!task || task->templ_names.size() < 2 || task->roi.empty()) {
            std::cerr << "invalid task " << name << '\n';
            return 1;
        }
        const std::vector<Scenario> scenarios = {
            { "first", 0 },
            { "middle", static_cast<int>(task->templ_names.size() / 2) },
            { "last", static_cast<int>(task->templ_names.size() - 1) },
            { "none", -1 },
        };
        for (const auto& scenario : scenarios) {
            cv::Mat image = background.clone();
            std::string expected_name;
            if (scenario.template_index >= 0) {
                expected_name = task->templ_names[scenario.template_index];
                const cv::Mat templ = asst::TemplResource::get_instance().get_templ(expected_name);
                if (templ.empty() || templ.cols > task->roi.width || templ.rows > task->roi.height) {
                    std::cerr << "invalid template " << expected_name << '\n';
                    return 1;
                }
                const int x = task->roi.x + (task->roi.width - templ.cols) / 2;
                const int y = task->roi.y + (task->roi.height - templ.rows) / 2;
                templ.copyTo(image(cv::Rect(x, y, templ.cols, templ.rows)));
            }

            asst::Matcher matcher(image, task->roi);
            matcher.set_log_tracing(false);
            matcher.set_task_info(task);
            const auto result = matcher.analyze();
            const bool hit_expected = scenario.template_index >= 0;
            const bool correct = hit_expected ? result && result->templ_name == expected_name : !result;
            valid &= correct;
            std::cout << "CHECK task=" << name << " templates=" << task->templ_names.size() << " case=" << scenario.name
                      << " correct=" << correct << " hit=" << (result ? result->templ_name : "-")
                      << " score=" << (result ? result->score : 0.0) << '\n';
            if (!correct) {
                continue;
            }

            for (int i = 0; i < 3; ++i) {
                matcher.analyze();
            }
            const auto estimate_start = Clock::now();
            matcher.analyze();
            const double estimate_us = std::chrono::duration<double, std::micro>(Clock::now() - estimate_start).count();
            const int iterations = std::clamp(static_cast<int>(150'000.0 / std::max(estimate_us, 1.0)), 3, 2000);
            std::vector<double> samples;
            for (int sample = 0; sample < 7; ++sample) {
                const auto start = Clock::now();
                for (int i = 0; i < iterations; ++i) {
                    matcher.analyze();
                }
                samples.emplace_back(
                    std::chrono::duration<double, std::micro>(Clock::now() - start).count() / iterations);
            }
            std::ranges::sort(samples);
            std::cout << "PERF task=" << name << " templates=" << task->templ_names.size() << " case=" << scenario.name
                      << " median_us=" << samples[samples.size() / 2] << " min_us=" << samples.front()
                      << " iterations=" << iterations << '\n';
        }
    }
    asst::ResourceLoader::get_instance().cancel();
    return valid ? 0 : 1;
}
