#include "planner.hpp"
#include "report.hpp"

#include <iostream>
#include <sstream>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, std::string_view name) {
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        ++failures;
    }
}

void test_small_job() {
    const std::vector<Job> jobs{{1, 4, 2, true, Priority::normal}};
    const auto plan = make_plan(jobs, 10);
    expect(plan.scheduled.size() == 1, "one job scheduled");
    expect(plan.remaining_sheets == 6, "four sheets used");
    const auto report = summarize(plan, 200'000);
    expect(report.total_sheets == 4, "report sheet total");
    expect(report.total_cost_micros == 800'000, "report cost total");
}

void test_bad_job_and_exact_budget() {
    const std::vector<Job> jobs{
        {11, 0, 1, false, Priority::urgent},
        {12, 2, 1, false, Priority::normal},
    };
    std::ostringstream log;
    const auto plan = make_plan(jobs, 2, {LogLevel::info, &log});
    expect(plan.invalid == std::vector<int>{11}, "zero pages is invalid");
    expect(plan.scheduled.size() == 1, "exact budget fits");
    expect(plan.remaining_sheets == 0, "no sheets left");
    expect(log.str().find("WARN event=invalid_job job_id=11") != std::string::npos,
           "invalid-job diagnostic includes ID");
}

void test_validation_boundaries() {
    expect(valid_job({1, 1, 49, false, Priority::normal}), "49 pages valid");
    expect(valid_job({2, 1, 50, false, Priority::normal}), "50 pages valid");
    expect(!valid_job({3, 1, 51, false, Priority::normal}), "51 pages invalid");
    expect(!valid_job({4, 0, 1, false, Priority::normal}), "0 pages invalid");
    expect(valid_job({5, 1, 1, false, Priority::normal}), "1 page 1 copy valid");
    expect(valid_job({6, 100, 1, false, Priority::normal}), "100 pages valid");
    expect(!valid_job({7, 101, 1, false, Priority::normal}), "101 pages invalid");
    expect(!valid_job({8, 1, 0, false, Priority::normal}), "0 copies invalid");
    expect(valid_job({9, 100, 50, false, Priority::normal}), "100 pages 50 copies valid");
    expect(!valid_job({10, -1, 2, false, Priority::normal}), "negative pages invalid");

    const std::vector<Job> jobs{
        {101, 0, 1, false, Priority::urgent},
        {102, 101, 1, false, Priority::normal},
        {103, 1, 50, false, Priority::normal},
        {104, 1, 0, false, Priority::normal},
        {105, 1, 51, false, Priority::urgent},
    };
    const auto plan = make_plan(jobs, 60);
    expect(plan.invalid == std::vector<int>{101, 102, 104, 105},
           "invalid jobs order");
    expect(plan.scheduled.size() == 1 && plan.scheduled[0].id == 103 &&
               plan.scheduled[0].sheets == 50,
           "50 copy job scheduled");
    expect(plan.remaining_sheets == 10, "invalid jobs spend no paper");
}

void test_sheets_math() {
    expect(required_sheets({1, 3, 2, true, Priority::normal}) == 4, "3p x 2c duplex = 4");
    expect(required_sheets({2, 3, 2, false, Priority::normal}) == 6, "3p x 2c = 6");
    expect(required_sheets({3, 5, 3, true, Priority::normal}) == 9, "5p x 3c duplex = 9");
    expect(required_sheets({4, 5, 3, false, Priority::normal}) == 15, "5p x 3c = 15");
    expect(required_sheets({5, 1, 1, true, Priority::normal}) == 1, "1p x 1c duplex = 1");
    expect(required_sheets({6, 1, 3, true, Priority::normal}) == 3, "1p x 3c duplex = 3");
    expect(required_sheets({7, 2, 2, true, Priority::normal}) == 2, "2p x 2c duplex = 2");
    expect(required_sheets({8, 5, 2, true, Priority::normal}) == 6, "5p x 2c duplex = 6");
    expect(required_sheets({9, 99, 2, true, Priority::normal}) == 100, "99p x 2c duplex = 100");
    expect(required_sheets({10, 100, 50, true, Priority::normal}) == 2500, "100p x 50c duplex = 2500");
    expect(required_sheets({11, 100, 50, false, Priority::normal}) == 5000, "100p x 50c simplex = 5000");
}

void test_priority_and_budget_order() {
    const std::vector<Job> jobs{
        {10, 6, 1, false, Priority::normal},
        {20, 3, 2, true, Priority::urgent},
        {30, 1, 1, false, Priority::normal},
        {40, 2, 1, false, Priority::urgent},
    };
    const auto plan = make_plan(jobs, 7);
    expect(plan.scheduled.size() == 3, "three jobs scheduled");
    if (plan.scheduled.size() == 3) {
        expect(plan.scheduled[0].id == 20 && plan.scheduled[0].sheets == 4, "first urgent scheduled first");
        expect(plan.scheduled[1].id == 40 && plan.scheduled[1].sheets == 2, "second urgent scheduled second");
        expect(plan.scheduled[2].id == 30 && plan.scheduled[2].sheets == 1, "small normal fits after defer");
    }
    expect(plan.deferred == std::vector<int>{10}, "oversized normal deferred");
    expect(plan.remaining_sheets == 0, "exact budget consumed");

    const auto zero_budget = make_plan(jobs, 0);
    expect(zero_budget.scheduled.empty(), "zero budget schedules nothing");
    expect(zero_budget.deferred == std::vector<int>{20, 40, 10, 30},
           "deferred order matches priority order");
    expect(zero_budget.remaining_sheets == 0, "zero budget remains zero");

    const auto empty_plan = make_plan({}, 10);
    const auto empty_report = summarize(empty_plan, 200'000);
    expect(empty_plan.scheduled.empty() && empty_plan.deferred.empty() && empty_plan.invalid.empty(),
           "empty input = empty plan");
    expect(empty_plan.remaining_sheets == 10, "empty input keeps full budget");
    expect(empty_report.total_sheets == 0 && empty_report.total_cost_micros == 0,
           "empty report totals are zero");
}

void test_large_cost_64bit() {
    const std::vector<Job> bulk_jobs{
        {301, 80, 40, false, Priority::normal},
        {302, 4, 2, true, Priority::normal},
    };
    const auto plan = make_plan(bulk_jobs, 4'000);
    const auto report = summarize(plan, 1'000'000);
    expect(report.lines.size() == 2, "bulk schedules two jobs");
    if (report.lines.size() == 2) {
        expect(report.lines[0].sheets == 3200 && report.lines[0].cost_micros == 3'200'000'000LL,
               "line cost fits 64-bit without overflow");
        expect(report.lines[1].sheets == 4 && report.lines[1].cost_micros == 4'000'000LL,
               "second bulk line cost");
    }
    expect(report.total_sheets == 3204, "bulk total sheets");
    expect(plan.remaining_sheets == 796, "bulk remaining sheets");
    expect(report.total_cost_micros == 3'204'000'000LL, "bulk 64-bit total cost");

    const auto max_plan = make_plan({{401, 100, 50, false, Priority::normal}}, 5'000);
    const auto max_report = summarize(max_plan, 1'000'000);
    expect(max_report.total_sheets == 5000 && max_plan.remaining_sheets == 0, "max budget exact fit");
    expect(max_report.total_cost_micros == 5'000'000'000LL, "max contract cost fits 64-bit");

    const auto free_report = summarize(max_plan, 0);
    expect(free_report.total_cost_micros == 0, "zero price gives zero cost");
}

void test_plan_to_rendered_report() {
    const std::vector<Job> busy_jobs{
        {201, 6, 1, false, Priority::normal},
        {202, 3, 2, true, Priority::urgent},
        {203, 1, 50, false, Priority::normal},
        {204, 1, 1, false, Priority::normal},
    };
    const auto plan = make_plan(busy_jobs, 8);
    const auto report = summarize(plan, 200'000);
    const std::string expected_busy =
        "Job 202 | sheets=4 | cost_micros=800000\n"
        "Job 204 | sheets=1 | cost_micros=200000\n"
        "Deferred: 201 203\n"
        "Invalid:\n"
        "Total sheets: 5\n"
        "Remaining sheets: 3\n"
        "Total cost (micro-UAH): 1000000\n";
    expect(render_report(plan, report) == expected_busy, "busy e2e rendered report");

    const std::vector<Job> mixed_jobs{
        {501, 0, 1, false, Priority::urgent},
        {502, 5, 2, true, Priority::normal},
        {503, 10, 1, false, Priority::urgent},
    };
    const auto mixed_plan = make_plan(mixed_jobs, 8);
    const auto mixed_report = summarize(mixed_plan, 100'000);
    const std::string expected_mixed =
        "Job 502 | sheets=6 | cost_micros=600000\n"
        "Deferred: 503\n"
        "Invalid: 501\n"
        "Total sheets: 6\n"
        "Remaining sheets: 2\n"
        "Total cost (micro-UAH): 600000\n";
    expect(render_report(mixed_plan, mixed_report) == expected_mixed,
           "report excludes deferred and invalid from totals");
}

void test_diagnostics_levels() {
    const std::vector<Job> jobs{
        {201, 6, 1, false, Priority::normal},
        {202, 3, 2, true, Priority::urgent},
        {203, 1, 50, false, Priority::normal},
        {204, 1, 1, false, Priority::normal},
    };
    std::ostringstream log_debug;
    std::ostringstream log_info;
    std::ostringstream log_off;

    const auto plan_debug = make_plan(jobs, 8, {LogLevel::debug, &log_debug});
    const auto plan_info = make_plan(jobs, 8, {LogLevel::info, &log_info});
    const auto plan_off = make_plan(jobs, 8, {LogLevel::off, &log_off});

    const std::string target_debug =
        "DEBUG event=job_considered job_id=202 priority=urgent sheets=4 remaining_sheets=8";
    expect(log_debug.str().find(target_debug) != std::string::npos,
           "debug level emits targeted job_considered record");
    expect(log_debug.str().find("INFO event=job_scheduled job_id=202 sheets=4") != std::string::npos,
           "debug level keeps info records");

    expect(log_info.str().find("DEBUG ") == std::string::npos,
           "info level omits targeted debug record");
    expect(log_info.str().find("INFO event=job_scheduled job_id=202 sheets=4") != std::string::npos,
           "info level emits info records");

    expect(log_off.str().empty(), "off level stays silent");

    const auto report_debug = render_report(plan_debug, summarize(plan_debug, 200'000));
    const auto report_info = render_report(plan_info, summarize(plan_info, 200'000));
    const auto report_off = render_report(plan_off, summarize(plan_off, 200'000));
    expect(report_debug == report_info && report_info == report_off,
           "log level does not change plan or report");
    expect(plan_debug.remaining_sheets == plan_info.remaining_sheets &&
               plan_info.remaining_sheets == plan_off.remaining_sheets &&
               plan_debug.deferred == plan_off.deferred &&
               plan_debug.invalid == plan_off.invalid,
           "log level does not change plan fields");
}

}

int main() {
    test_small_job();
    test_bad_job_and_exact_budget();
    // My tests
    test_validation_boundaries();
    test_sheets_math();
    test_priority_and_budget_order();
    test_large_cost_64bit();
    test_plan_to_rendered_report();
    test_diagnostics_levels();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All checks passed\n";
    return 0;
}
