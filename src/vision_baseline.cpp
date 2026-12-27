#include "AsstCaller.h"
#include "Config/ResourceLoader.h"
#include "Config/TaskData.h"
#include "Config/TemplResource.h"
#include "MaaUtils/NoWarningCV.hpp"
#include "Utils/Logger.hpp"
#include "Vision/Matcher.h"
#include "Vision/MultiMatcher.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;
volatile uint64_t sink = 0;

struct Timing
{
    double median_us = 0.0;
    double min_us = 0.0;
    int iterations = 0;
};

template <typename F>
Timing measure(F&& fn, double target_ms = 60.0, int samples = 5, int min_iterations = 3)
{
    for (int i = 0; i < 3; ++i) {
        fn();
    }
    const auto estimate_start = Clock::now();
    fn();
    const double estimate_us =
        std::max(0.01, std::chrono::duration<double, std::micro>(Clock::now() - estimate_start).count());
    const int iterations = std::clamp(static_cast<int>(target_ms * 1000.0 / estimate_us), min_iterations, 20'000);
    std::vector<double> values;
    values.reserve(samples);
    for (int sample = 0; sample < samples; ++sample) {
        const auto start = Clock::now();
        for (int i = 0; i < iterations; ++i) {
            fn();
        }
        values.emplace_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count() / iterations);
    }
    std::ranges::sort(values);
    return { values[values.size() / 2], values.front(), iterations };
}

asst::MatcherConfig::Params params_from_task(const asst::MatchTaskInfo& task)
{
    asst::MatcherConfig::Params params;
    for (const auto& name : task.templ_names) {
        params.templs.emplace_back(name);
    }
    params.templ_thres = task.templ_thresholds;
    params.methods = task.methods;
    params.mask_ranges = task.mask_ranges;
    params.color_scales = task.color_scales;
    params.color_close = task.color_close;
    params.pure_color = task.pure_color;
    params.nms_distance = task.nms_distance;
    return params;
}

asst::MatcherConfig::Params first_only(asst::MatcherConfig::Params params)
{
    if (params.templs.size() > 1) {
        params.templs.resize(1);
        params.templ_thres.resize(1);
        if (!params.methods.empty()) {
            params.methods.resize(1);
        }
    }
    return params;
}

size_t template_preprocessing(const asst::MatcherConfig::Params& params)
{
    size_t total = 0;
    for (size_t i = 0; i < params.templs.size(); ++i) {
        if (!std::holds_alternative<std::string>(params.templs[i])) {
            continue;
        }
        const auto& name = std::get<std::string>(params.templs[i]);
        const auto& templ = asst::TemplResource::get_instance().get_templ(name);
        cv::Mat rgb;
        cv::cvtColor(templ, rgb, cv::COLOR_BGR2RGB);
        total += rgb.total();
        if (params.mask_ranges.empty()) {
            continue;
        }
        cv::Mat gray;
        cv::cvtColor(templ, gray, cv::COLOR_BGR2GRAY);
        cv::Mat mask;
        for (const auto& range : params.mask_ranges) {
            cv::Mat current;
            if (std::holds_alternative<asst::MatchTaskInfo::GrayRange>(range)) {
                const auto& bounds = std::get<asst::MatchTaskInfo::GrayRange>(range);
                cv::inRange(gray, bounds.first, bounds.second, current);
            }
            else {
                const auto& bounds = std::get<asst::MatchTaskInfo::ColorRange>(range);
                cv::inRange(rgb, bounds.first, bounds.second, current);
            }
            if (mask.empty()) {
                mask = std::move(current);
            }
            else {
                cv::bitwise_or(mask, current, mask);
            }
        }
        if (params.mask_close) {
            const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
            cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, kernel);
        }
        total += cv::countNonZero(mask);
    }
    return total;
}

size_t split_rgb(const cv::Mat& rgb)
{
    std::array<cv::Mat, 3> channels;
    cv::split(rgb, channels.data());
    return channels[0].total() + channels[1].total() + channels[2].total();
}

struct NmsItem
{
    cv::Rect rect;
    float score = 0.0F;
};

struct NmsResult
{
    std::vector<NmsItem> items;
    uint64_t candidates = 0;
    uint64_t comparisons = 0;
};

NmsResult run_current_nms(const cv::Mat& matched, const cv::Size& templ, double threshold, int min_distance)
{
    NmsResult output;
    for (int i = 0; i != matched.rows; ++i) {
        for (int j = 0; j != matched.cols; ++j) {
            const float value = matched.at<float>(i, j);
            if (value < threshold || std::isnan(value) || std::isinf(value)) {
                continue;
            }
            ++output.candidates;
            const cv::Rect rect(j, i, templ.width, templ.height);
            bool need_push = true;
            for (auto iter = output.items.rbegin(); iter != output.items.rend(); ++iter) {
                ++output.comparisons;
                if (std::abs(j - iter->rect.x) >= min_distance || std::abs(i - iter->rect.y) >= min_distance) {
                    continue;
                }
                if (iter->score < value) {
                    iter->rect = rect;
                    iter->score = value;
                }
                need_push = false;
                break;
            }
            if (need_push) {
                output.items.emplace_back(NmsItem { rect, value });
            }
        }
    }
    return output;
}

cv::Mat make_scene(const cv::Mat& base, const cv::Mat& templ, int step_x, int step_y, bool single)
{
    cv::Mat scene = base.clone();
    if (single) {
        templ.copyTo(scene(cv::Rect(100, 80, templ.cols, templ.rows)));
        return scene;
    }
    for (int y = 10; y + templ.rows <= scene.rows; y += step_y) {
        for (int x = 10; x + templ.cols <= scene.cols; x += step_x) {
            templ.copyTo(scene(cv::Rect(x, y, templ.cols, templ.rows)));
        }
    }
    return scene;
}

int main(int argc, char** argv)
{
    if (argc != 4) {
        std::cerr << "usage: vision_baseline <maa-repo> <screenshot> <user-dir>\n";
        return 2;
    }
    const std::filesystem::path repo = argv[1];
    const std::filesystem::path user_dir = argv[2];
    std::filesystem::create_directories(user_dir);
    AsstSetUserDir(user_dir.string().c_str());
    if (!AsstLoadResource(repo.string().c_str())) {
        std::cerr << "resource load failed\n";
        return 1;
    }
    asst::Logger::level::debug.set_enabled(false);
    asst::Logger::level::trace.set_enabled(false);

    cv::Mat base = cv::imread(argv[3], cv::IMREAD_COLOR);
    if (base.empty()) {
        std::cerr << "screenshot load failed\n";
        return 1;
    }
    if (base.size() != cv::Size(1280, 720)) {
        cv::resize(base, base, cv::Size(1280, 720));
    }
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "opencv=" << CV_VERSION << " threads=" << cv::getNumThreads() << "\n";

    const std::vector<std::string> task_names = {
        "StartUp", "ChangeToRaidDifficulty", "StartWithSanity", "GameStart", "AwardFinished",
        "PRTS1",   "CreditShop-Bought",      "Annihilation",
    };
    for (const auto& name : task_names) {
        const auto task = asst::Task.get<asst::MatchTaskInfo>(name);
        if (!task || task->templ_names.empty() || task->roi.empty()) {
            std::cout << "TASK " << name << " skipped\n";
            continue;
        }
        const auto params = params_from_task(*task);
        const auto& first_templ = asst::TemplResource::get_instance().get_templ(task->templ_names.front());
        if (first_templ.empty() || first_templ.cols > task->roi.width || first_templ.rows > task->roi.height) {
            std::cout << "TASK " << name << " invalid-template\n";
            continue;
        }
        cv::Mat image = base.clone();
        first_templ.copyTo(image(cv::Rect(task->roi.x, task->roi.y, first_templ.cols, first_templ.rows)));
        const cv::Mat roi_image = image(asst::make_rect<cv::Rect>(task->roi));
        const auto first_params = first_only(params);
        const auto all_raw = asst::Matcher::preproc_and_match(roi_image, params);
        if (all_raw.empty()) {
            std::cout << "TASK " << name << " no-result\n";
            continue;
        }
        const auto all_timing = measure([&] {
            const auto raw = asst::Matcher::preproc_and_match(roi_image, params);
            sink ^= raw.size();
            return raw.size();
        });
        const auto first_timing = measure([&] {
            const auto raw = asst::Matcher::preproc_and_match(roi_image, first_params);
            sink ^= raw.size();
            return raw.size();
        });
        const auto preprocessing_timing = measure([&] {
            const size_t value = template_preprocessing(params);
            sink ^= value;
            return value;
        });
        cv::Mat rgb_roi;
        cv::cvtColor(roi_image, rgb_roi, cv::COLOR_BGR2RGB);
        const auto split_timing = measure([&] {
            const size_t value = split_rgb(rgb_roi);
            sink ^= value;
            return value;
        });
        const char* path = all_raw.front().path == asst::Matcher::MatchPath::Optimized ? "optimized" : "opencv";
        std::cout << "TASK " << name << " templates=" << params.templs.size() << " roi=" << task->roi.width << 'x'
                  << task->roi.height << " templ=" << first_templ.cols << 'x' << first_templ.rows << " path=" << path
                  << '\n';
        std::cout << "  all_us=" << all_timing.median_us << " first_us=" << first_timing.median_us
                  << " saved_pct=" << (100.0 * (all_timing.median_us - first_timing.median_us) / all_timing.median_us)
                  << " preprocessing_us=" << preprocessing_timing.median_us << " split_us=" << split_timing.median_us
                  << '\n';
    }

    const auto& templ = asst::TemplResource::get_instance().get_templ(
        asst::Task.get<asst::MatchTaskInfo>("StartWithSanity")->templ_names.front());
    const std::vector<std::pair<std::string, cv::Mat>> scenes = {
        { "single", make_scene(base, templ, 0, 0, true) },
        { "grid", make_scene(base, templ, templ.cols + 24, templ.rows + 24, false) },
    };
    for (const auto& [name, scene] : scenes) {
        asst::MatcherConfig::Params params;
        params.templs.emplace_back(templ);
        params.templ_thres = { 0.8 };
        params.methods = { asst::MatchMethod::Ccoeff };
        const auto raw = asst::Matcher::preproc_and_match(scene, params);
        if (raw.empty()) {
            continue;
        }
        const int min_distance = std::min(templ.cols, templ.rows) / 2;
        const auto initial_start = Clock::now();
        const auto initial = run_current_nms(raw.front().matched, templ.size(), 0.8, min_distance);
        const double initial_nms_us = std::chrono::duration<double, std::micro>(Clock::now() - initial_start).count();
        const auto match_timing = measure([&] {
            const auto value = asst::Matcher::preproc_and_match(scene, params);
            sink ^= value.size();
            return value.size();
        });
        Timing nms_timing { initial_nms_us, initial_nms_us, 1 };
        if (initial.comparisons <= 50'000'000) {
            nms_timing = measure(
                [&] {
                    const auto latest = run_current_nms(raw.front().matched, templ.size(), 0.8, min_distance);
                    sink ^= latest.items.size();
                    return latest.items.size();
                },
                20.0,
                3,
                1);
        }
        size_t actual_count = initial.items.size();
        if (initial.comparisons <= 50'000'000) {
            asst::MultiMatcher multi(scene);
            multi.set_roi(asst::Rect { 0, 0, scene.cols, scene.rows });
            multi.set_params(params);
            multi.set_log_tracing(false);
            const auto actual = multi.analyze();
            actual_count = actual ? actual->size() : 0;
        }
        std::cout << "NMS " << name << " candidates=" << initial.candidates << " retained=" << initial.items.size()
                  << " comparisons=" << initial.comparisons << " actual_retained=" << actual_count << '\n';
        std::cout << "  match_us=" << match_timing.median_us << " nms_us=" << nms_timing.median_us
                  << " nms_match_ratio=" << (nms_timing.median_us / match_timing.median_us) << '\n';
    }

    asst::ResourceLoader::get_instance().cancel();
    std::cout << "sink=" << sink << '\n';
    return 0;
}
