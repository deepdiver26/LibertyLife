#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

struct ProcessMemorySample {
    double   elapsedSeconds = 0.0;
    uint32_t workingSetMB   = 0;
    uint32_t peakWorkingMB  = 0;
    uint32_t privateBytesMB = 0;
    uint32_t virtualUsedMB  = 0;
    size_t   peds3D         = 0;
    size_t   peds2D         = 0;
    uint64_t raycastsTotal  = 0;
    std::string timestamp;
};

class ProcessTelemetry {
public:
    static ProcessTelemetry& Instance();

    void SetBaseDirectory(const std::string& baseDir);
    void SetMax3DBudget(size_t budget) { m_max3DBudget = (budget > 0) ? budget : 200; }
    void OnSessionStart(bool laaEnabled);
    void RecordSample(size_t peds3D, size_t peds2D, uint64_t raycastsTotal);
    void OnSessionEnd();

    // Reads live OS memory counters for the current process
    static ProcessMemorySample CaptureCurrentMemory(double elapsedSec, size_t peds3D, size_t peds2D, uint64_t raycastsTotal);

    // Exports ASCII bar chart to LibertyLife_Process.log and SVG/HTML chart to LibertyLife_Telemetry_Graph.html
    void WriteHtmlGraph(const std::string& htmlPath = "LibertyLife_Telemetry_Graph.html") const;
    void AppendAsciiRamGraph(std::ostream& os) const;

    const ProcessMemorySample& GetLatestSample() const { return m_latest; }
    const std::string& GetStartTimeStr() const { return m_startTimeStr; }
    uint32_t GetPid() const { return m_pid; }
    bool IsLaaEnabled() const { return m_laaEnabled; }

private:
    ProcessTelemetry() = default;
    static std::string CurrentTimestamp();

    uint32_t m_pid = 0;
    bool m_laaEnabled = false;
    ULONGLONG m_startTickMs = 0;
    std::string m_startTimeStr;
    std::string m_exePath;
    std::string m_baseDir;
    size_t m_max3DBudget = 200;
    ProcessMemorySample m_latest{};
    std::vector<ProcessMemorySample> m_samples;
};
