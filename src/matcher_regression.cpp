#include "AsstCaller.h"
#include "Config/ResourceLoader.h"
#include "Config/TaskData.h"
#include "MaaUtils/NoWarningCV.hpp"
#include "Utils/Logger.hpp"
#include "Vision/Matcher.h"
#include "Vision/MultiMatcher.h"

#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

asst::MatcherConfig::Params make_params(const std::vector<cv::Mat>& templs, double threshold = 0.98)
{
    asst::MatcherConfig::Params params;
    for (const auto& templ : templs) {
        params.templs.emplace_back(templ);
        params.templ_thres.emplace_back(threshold);
        params.methods.emplace_back(asst::MatchMethod::Ccoeff);
    }
    return params;
}

void print_result(const std::string& name, const asst::Matcher::ResultOpt& result)
{
    std::cout << "CASE " << name;
    if (!result) {
        std::cout << " null\n";
        return;
    }
    const auto& rect = result->rect;
    std::cout << " rect=" << rect.x << ',' << rect.y << ',' << rect.width << ',' << rect.height
              << " score=" << result->score << " templ=" << (result->templ_name.empty() ? "-" : result->templ_name)
              << '\n';
}

void run_case(
    const std::string& name,
    const cv::Mat& image,
    const asst::MatcherConfig::Params& params,
    const asst::Rect& roi)
{
    asst::Matcher matcher(image, roi);
    matcher.set_log_tracing(false);
    matcher.set_params(params);
    print_result(name, matcher.analyze());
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

int main(int argc, char** argv)
{
    if (argc != 4) {
        std::cerr << "usage: matcher_regression <maa-repo> <screenshot> <user-dir>\n";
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
    std::cout << std::fixed << std::setprecision(9);

    cv::Mat image(128, 192, CV_8UC3);
    cv::RNG rng(123'456);
    rng.fill(image, cv::RNG::UNIFORM, 0, 256);
    cv::rectangle(image, cv::Rect(20, 20, 24, 20), cv::Scalar(20, 220, 80), 2);
    cv::circle(image, cv::Point(82, 70), 8, cv::Scalar(230, 40, 30), 2);
    cv::line(image, cv::Point(120, 30), cv::Point(143, 49), cv::Scalar(30, 80, 240), 2);
    const cv::Mat a = image(cv::Rect(20, 20, 24, 20)).clone();
    const cv::Mat b = image(cv::Rect(70, 60, 24, 20)).clone();
    const cv::Mat c = image(cv::Rect(120, 30, 24, 20)).clone();
    cv::Mat missing_a(20, 24, CV_8UC3);
    cv::Mat missing_b(20, 24, CV_8UC3);
    cv::Mat missing_c(20, 24, CV_8UC3);
    rng.fill(missing_a, cv::RNG::UNIFORM, 0, 256);
    rng.fill(missing_b, cv::RNG::UNIFORM, 0, 256);
    rng.fill(missing_c, cv::RNG::UNIFORM, 0, 256);
    const asst::Rect full_roi(0, 0, image.cols, image.rows);

    run_case("first", image, make_params({ a, missing_a, b }), full_roi);
    run_case("middle", image, make_params({ missing_a, b, a }), full_roi);
    run_case("last", image, make_params({ missing_a, missing_b, c }), full_roi);
    run_case("none", image, make_params({ missing_a, missing_b, missing_c }), full_roi);
    run_case("multiple", image, make_params({ a, b, c }), full_roi);
    run_case("single", image, make_params({ b }), full_roi);
    run_case("roi", image, make_params({ missing_a, c }), asst::Rect(10, 10, 150, 100));

    auto masked = make_params({ missing_a, a, b });
    masked.mask_ranges = { asst::MatchTaskInfo::GrayRange { 50, 220 } };
    masked.mask_close = true;
    run_case("masked", image, masked, full_roi);

    auto rgb = make_params({ missing_a, b });
    rgb.methods = { asst::MatchMethod::RGBCount, asst::MatchMethod::RGBCount };
    rgb.color_scales = { asst::MatchTaskInfo::GrayRange { 80, 220 } };
    run_case("rgb_count", image, rgb, full_roi);

    auto hsv = rgb;
    hsv.methods = { asst::MatchMethod::HSVCount, asst::MatchMethod::HSVCount };
    run_case("hsv_count", image, hsv, full_roi);
    hsv.pure_color = true;
    run_case("hsv_pure_color", image, hsv, full_roi);

    asst::MultiMatcher multi_matcher(image, full_roi);
    multi_matcher.set_log_tracing(false);
    multi_matcher.set_params(make_params({ a, b, c }));
    const auto multi_result = multi_matcher.analyze();
    std::cout << "CASE multi_matcher count=" << (multi_result ? multi_result->size() : 0) << '\n';
    if (multi_result) {
        for (const auto& result : *multi_result) {
            const auto& rect = result.rect;
            std::cout << "MULTI rect=" << rect.x << ',' << rect.y << ',' << rect.width << ',' << rect.height
                      << " score=" << result.score << '\n';
        }
    }

    auto partial_error = make_params({ a, cv::Mat(200, 200, CV_8UC3, cv::Scalar(1, 2, 3)) });
    const auto partial_error_results = asst::Matcher::preproc_and_match(image, partial_error);
    std::cout << "CASE preproc_error_count=" << partial_error_results.size() << '\n';

    cv::Mat screenshot = cv::imread(argv[2], cv::IMREAD_COLOR);
    if (screenshot.empty()) {
        std::cerr << "screenshot load failed\n";
        return 1;
    }
    if (screenshot.size() != cv::Size(1280, 720)) {
        cv::resize(screenshot, screenshot, cv::Size(1280, 720));
    }
    for (const std::string name : { "StartUp", "ChangeToRaidDifficulty", "StartWithSanity", "GameStart" }) {
        const auto task = asst::Task.get<asst::MatchTaskInfo>(name);
        if (!task || task->templ_names.empty() || task->roi.empty()) {
            continue;
        }
        const auto params = params_from_task(*task);
        run_case("real_" + name, screenshot, params, task->roi);
    }
    asst::ResourceLoader::get_instance().cancel();
    return 0;
}
