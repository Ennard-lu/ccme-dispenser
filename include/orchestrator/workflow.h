#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

namespace ccme::orchestrator {

enum class WorkflowState {
    kIdle,
    kHoming,
    kInjectingWater,
    kHeating,
    kStirring,
    kCheckingDissolution,
    kDispensing,
    kMovingToVial,
    kCleaningInjectingWater,
    kCleaningStirring,
    kCleaningDispensing,
    kComplete,
    kError,
};

enum class WorkflowError {
    kAlreadyRunning,
    kNotRunning,
    kNotInError,
    kNotInDissolution,
    kInvalidParams,
    kModuleUnavailable,
    kDispenseFailed,
    kDissolutionFailed,
};

struct WorkflowErrorInfo {
    // Machine-readable identifier, e.g. "fmc_home_failed".
    std::string code;
    // Human-readable description safe to display in the frontend.
    std::string message;
    // Suggested remediation.
    std::string hint;
    // Originating module: pump, pump2, stirrer, camera, fmc, orchestrator.
    std::string module;
    // Workflow stage at which the error happened.
    std::string stage;
    bool recoverable{true};
    // Unix epoch milliseconds.
    std::int64_t timestamp_ms{0};
};

struct WorkflowSnapshot {
    WorkflowState state{WorkflowState::kIdle};
    int current_vial{0};
    int total_vials{0};
    bool ai_check_skipped{false};
    bool dead_volume_enabled{false};
    double dead_volume_ml{0.0};
    std::optional<WorkflowErrorInfo> error;
};

[[nodiscard]] std::string ToString(WorkflowState state);

class Workflow {
public:
    Workflow();
    ~Workflow();

    Workflow(const Workflow&) = delete;
    Workflow& operator=(const Workflow&) = delete;
    Workflow(Workflow&&) noexcept;
    Workflow& operator=(Workflow&&) noexcept;

    std::expected<bool, WorkflowError> Start(double volume_ml, int stir_speed_rpm,
                                              double heat_temp_c, double dispense_volume_ml,
                                              bool dead_volume_enabled = false,
                                              double dead_volume_ml = 0.0);
    // Cleaning routine:
    //   1. Pump1 draws water_volume_ml of deionized water
    //   2. Stirrer starts at stir_speed_rpm
    //   3. Platform moves to vial slot 1 and pump2 empties the liquid into it
    std::expected<bool, WorkflowError> Clean(double water_volume_ml,
                                             int stir_speed_rpm);
    // Manual dissolution check: only valid while checking_dissolution.
    // Stops stirring, waits 10 seconds for the liquid to settle, performs one
    // AI check, then resumes stirring. Returns whether it dissolved.
    std::expected<bool, WorkflowError> CheckDissolutionNow();
    std::expected<bool, WorkflowError> Stop();
    // Stop the machine if needed, clear the latched error and return to idle.
    // Only valid when idle (clears a stale error) or in the error/complete state.
    std::expected<bool, WorkflowError> ClearError();

    [[nodiscard]] WorkflowState GetState() const;
    [[nodiscard]] std::string GetStateString() const;
    [[nodiscard]] int GetCurrentVial() const;
    [[nodiscard]] int GetTotalVials() const;
    [[nodiscard]] WorkflowSnapshot GetStatus() const;
    [[nodiscard]] std::optional<WorkflowErrorInfo> GetLastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ccme::orchestrator
