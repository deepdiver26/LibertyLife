#include "../include/ProcessTelemetry.h"
#include <psapi.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <algorithm>

#pragma comment(lib, "psapi.lib")

ProcessTelemetry& ProcessTelemetry::Instance() {
    static ProcessTelemetry s_instance;
    return s_instance;
}

void ProcessTelemetry::SetBaseDirectory(const std::string& baseDir) {
    m_baseDir = baseDir;
    if (!m_baseDir.empty() && m_baseDir.back() != '\\' && m_baseDir.back() != '/') {
        m_baseDir.push_back('\\');
    }
}

static std::string EscapeHtmlStr(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        switch (c) {
        case '&':  out += "&amp;"; break;
        case '<':  out += "&lt;"; break;
        case '>':  out += "&gt;"; break;
        case '"':  out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string ProcessTelemetry::CurrentTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tmNow{};
    localtime_s(&tmNow, &now);
    char buf[32] = {};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmNow);
    return std::string(buf);
}

ProcessMemorySample ProcessTelemetry::CaptureCurrentMemory(double elapsedSec, size_t peds3D, size_t peds2D, uint64_t raycastsTotal) {
    ProcessMemorySample s;
    s.elapsedSeconds = elapsedSec;
    s.peds3D = peds3D;
    s.peds2D = peds2D;
    s.raycastsTotal = raycastsTotal;
    s.timestamp = CurrentTimestamp();

    PROCESS_MEMORY_COUNTERS_EX pmc{ sizeof(PROCESS_MEMORY_COUNTERS_EX) };
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        s.workingSetMB   = static_cast<uint32_t>(pmc.WorkingSetSize / (1024 * 1024));
        s.peakWorkingMB  = static_cast<uint32_t>(pmc.PeakWorkingSetSize / (1024 * 1024));
        s.privateBytesMB = static_cast<uint32_t>(pmc.PrivateUsage / (1024 * 1024));
    }

    MEMORYSTATUSEX mem{ sizeof(MEMORYSTATUSEX) };
    if (GlobalMemoryStatusEx(&mem)) {
        s.virtualUsedMB = static_cast<uint32_t>((mem.ullTotalVirtual - mem.ullAvailVirtual) / (1024 * 1024));
    }
    return s;
}

void ProcessTelemetry::OnSessionStart(bool laaEnabled) {
    m_pid = GetCurrentProcessId();
    m_laaEnabled = laaEnabled;
    m_startTickMs = GetTickCount64();
    m_startTimeStr = CurrentTimestamp();
    m_samples.clear();

    char exeBuf[MAX_PATH] = {};
    GetModuleFileNameA(NULL, exeBuf, MAX_PATH);
    m_exePath = exeBuf;

    m_latest = CaptureCurrentMemory(0.0, 0, 0, 0);
    m_samples.push_back(m_latest);

    std::ofstream log(m_baseDir + "LibertyLife_Process.log", std::ios::app);
    if (log.is_open()) {
        log << "\n================================================================================\n"
            << "[EXECUTABLE SESSION START]\n"
            << "Executable   : " << m_exePath << "\n"
            << "Process PID  : " << m_pid << "\n"
            << "Started At   : " << m_startTimeStr << "\n"
            << "4GB LAA Mode : " << (m_laaEnabled ? "ENABLED (4096 MB Limit)" : "DISABLED (2048 MB Limit)") << "\n"
            << "Initial RAM  : WorkingSet=" << m_latest.workingSetMB << " MB | Private=" << m_latest.privateBytesMB
            << " MB | Virtual=" << m_latest.virtualUsedMB << " MB\n"
            << "--------------------------------------------------------------------------------\n"
            << "Timestamp           | Elapsed(s) | RAM(MB) | Peak(MB) | Priv(MB) | Virt(MB) | 3D/2D\n";
    }
    WriteHtmlGraph(m_baseDir + "LibertyLife_Telemetry_Graph.html");
}

void ProcessTelemetry::RecordSample(size_t peds3D, size_t peds2D, uint64_t raycastsTotal) {
    double elapsed = static_cast<double>(GetTickCount64() - m_startTickMs) / 1000.0;
    m_latest = CaptureCurrentMemory(elapsed, peds3D, peds2D, raycastsTotal);

    if (m_samples.size() >= 1800) {
        // True downsampling: keep every 2nd older sample so full-session trend is preserved
        std::vector<ProcessMemorySample> compacted;
        compacted.reserve(m_samples.size() / 2 + 1);
        for (size_t i = 0; i < m_samples.size(); i += 2) {
            compacted.push_back(std::move(m_samples[i]));
        }
        m_samples = std::move(compacted);
    }
    m_samples.push_back(m_latest);

    std::ofstream log(m_baseDir + "LibertyLife_Process.log", std::ios::app);
    if (log.is_open()) {
        log << m_latest.timestamp << " | "
            << std::setw(10) << std::fixed << std::setprecision(1) << m_latest.elapsedSeconds << " | "
            << std::setw(7) << m_latest.workingSetMB << " | "
            << std::setw(8) << m_latest.peakWorkingMB << " | "
            << std::setw(8) << m_latest.privateBytesMB << " | "
            << std::setw(8) << m_latest.virtualUsedMB << " | "
            << m_latest.peds3D << "/" << m_latest.peds2D << "\n";
    }

    if ((m_samples.size() % 5) == 0) {
        WriteHtmlGraph(m_baseDir + "LibertyLife_Telemetry_Graph.html");
    }
}

void ProcessTelemetry::AppendAsciiRamGraph(std::ostream& os) const {
    if (m_samples.empty()) return;

    uint32_t maxRam = 1;
    for (const auto& s : m_samples) {
        if (s.workingSetMB > maxRam) maxRam = s.workingSetMB;
    }

    os << "\n[ASCII RAM CONSUMPTION GRAPH (Working Set MB)]\n";
    size_t step = (m_samples.size() > 25) ? (m_samples.size() / 25) : 1;
    for (size_t i = 0; i < m_samples.size(); i += step) {
        const auto& s = m_samples[i];
        int bars = static_cast<int>((static_cast<double>(s.workingSetMB) / maxRam) * 40.0);
        if (bars < 1 && s.workingSetMB > 0) bars = 1;
        os << std::setw(6) << std::fixed << std::setprecision(0) << s.elapsedSeconds << "s | ";
        for (int b = 0; b < bars; ++b) os << '#';
        os << " " << s.workingSetMB << " MB (3D:" << s.peds3D << ")\n";
    }
}

void ProcessTelemetry::OnSessionEnd() {
    double elapsed = static_cast<double>(GetTickCount64() - m_startTickMs) / 1000.0;
    std::string endTime = CurrentTimestamp();
    m_latest = CaptureCurrentMemory(elapsed, m_latest.peds3D, m_latest.peds2D, m_latest.raycastsTotal);
    m_samples.push_back(m_latest);

    std::ofstream log(m_baseDir + "LibertyLife_Process.log", std::ios::app);
    if (log.is_open()) {
        log << "--------------------------------------------------------------------------------\n"
            << "[EXECUTABLE SESSION END]\n"
            << "Executable   : " << m_exePath << "\n"
            << "Process PID  : " << m_pid << "\n"
            << "Started At   : " << m_startTimeStr << "\n"
            << "Closed At    : " << endTime << "\n"
            << "Total Uptime : " << std::fixed << std::setprecision(1) << elapsed << " seconds\n"
            << "Peak RAM     : " << m_latest.peakWorkingMB << " MB Working Set | Final Private=" << m_latest.privateBytesMB << " MB\n";
        AppendAsciiRamGraph(log);
        log << "================================================================================\n";
    }
    WriteHtmlGraph(m_baseDir + "LibertyLife_Telemetry_Graph.html");
}

void ProcessTelemetry::WriteHtmlGraph(const std::string& htmlPath) const {
    if (m_samples.empty()) return;

    std::ofstream html(htmlPath, std::ios::trunc);
    if (!html.is_open()) return;

    uint32_t maxRam = 100;
    uint32_t peakRam = 0;
    for (const auto& s : m_samples) {
        if (s.workingSetMB > maxRam) maxRam = s.workingSetMB;
        if (s.privateBytesMB > maxRam) maxRam = s.privateBytesMB;
        if (s.peakWorkingMB > peakRam) peakRam = s.peakWorkingMB;
    }
    maxRam = ((maxRam + 99) / 100) * 100;

    const int W = 900, H = 320, PAD = 50;
    std::ostringstream ramPts, privPts, pedPts;
    size_t n = m_samples.size();
    for (size_t i = 0; i < n; ++i) {
        double x = (n == 1) ? (W / 2.0) : (PAD + (static_cast<double>(i) / (n - 1)) * (W - 2 * PAD));
        double yRam  = H - PAD - (static_cast<double>(m_samples[i].workingSetMB) / maxRam) * (H - 2 * PAD);
        double yPriv = H - PAD - (static_cast<double>(m_samples[i].privateBytesMB) / maxRam) * (H - 2 * PAD);
        double maxPedsD = static_cast<double>(m_max3DBudget > 0 ? m_max3DBudget : 200);
        double clampedPeds = (m_samples[i].peds3D > m_max3DBudget) ? maxPedsD : static_cast<double>(m_samples[i].peds3D);
        double yPed  = H - PAD - (clampedPeds / maxPedsD) * (H - 2 * PAD);
        ramPts  << std::fixed << std::setprecision(1) << x << "," << yRam << " ";
        privPts << std::fixed << std::setprecision(1) << x << "," << yPriv << " ";
        pedPts  << std::fixed << std::setprecision(1) << x << "," << yPed << " ";
    }

    html << "<!DOCTYPE html><html><head><meta charset='utf-8'>"
         << "<title>LibertyLife - GTA III Process & RAM Telemetry</title>"
         << "<style>body{background:#0f172a;color:#e2e8f0;font-family:Segoe UI,sans-serif;padding:24px;}"
         << ".card{background:#1e293b;border-radius:10px;padding:20px;max-width:960px;margin:auto;box-shadow:0 8px 24px rgba(0,0,0,.4);}"
         << ".grid{display:grid;grid-template-columns:repeat(4,1fr);gap:12px;margin:16px 0;}"
         << ".stat{background:#0f172a;padding:12px;border-radius:8px;border:1px solid #334155;}"
         << ".lbl{font-size:12px;color:#94a3b8;}.val{font-size:20px;font-weight:700;color:#38bdf8;}"
         << "</style></head><body><div class='card'>"
         << "<h2>LibertyLife & OverDrive — Executable & RAM Telemetry</h2>"
         << "<p><b>Executable:</b> " << EscapeHtmlStr(m_exePath) << " (PID " << m_pid << ")<br>"
         << "<b>Started:</b> " << m_startTimeStr << " | <b>Last Sample:</b> " << m_latest.timestamp
         << " | <b>4GB LAA:</b> " << (m_laaEnabled ? "ENABLED" : "DISABLED") << "</p>"
         << "<div class='grid'>"
         << "<div class='stat'><div class='lbl'>Working Set RAM</div><div class='val'>" << m_latest.workingSetMB << " MB</div></div>"
         << "<div class='stat'><div class='lbl'>Peak Working Set</div><div class='val'>" << peakRam << " MB</div></div>"
         << "<div class='stat'><div class='lbl'>3D Bubble Peds</div><div class='val'>" << m_latest.peds3D << " / " << m_max3DBudget << "</div></div>"
         << "<div class='stat'><div class='lbl'>Uptime</div><div class='val'>" << std::fixed << std::setprecision(1) << m_latest.elapsedSeconds << " s</div></div>"
         << "</div>"
         << "<svg width='" << W << "' height='" << H << "' style='background:#0b1120;border-radius:8px;border:1px solid #334155;'>"
         << "<line x1='" << PAD << "' y1='" << (H - PAD) << "' x2='" << (W - PAD) << "' y2='" << (H - PAD) << "' stroke='#475569'/>"
         << "<line x1='" << PAD << "' y1='" << PAD << "' x2='" << PAD << "' y2='" << (H - PAD) << "' stroke='#475569'/>"
         << "<text x='10' y='" << PAD << "' fill='#94a3b8' font-size='11'>" << maxRam << " MB</text>"
         << "<text x='10' y='" << (H - PAD) << "' fill='#94a3b8' font-size='11'>0 MB</text>"
         << "<polyline fill='none' stroke='#38bdf8' stroke-width='2.5' points='" << ramPts.str() << "'/>"
         << "<polyline fill='none' stroke='#a855f7' stroke-width='2' stroke-dasharray='5,4' points='" << privPts.str() << "'/>"
         << "<polyline fill='none' stroke='#22c55e' stroke-width='2' points='" << pedPts.str() << "'/>"
         << "</svg>"
         << "<p style='font-size:13px;color:#94a3b8;'>Legend: <span style='color:#38bdf8'>&#9644; Working Set RAM (MB)</span> &nbsp; "
         << "<span style='color:#a855f7'>&#9644; Private Commit RAM (MB)</span> &nbsp; "
         << "<span style='color:#22c55e'>&#9644; 3D Bubble Peds (scaled 0-" << m_max3DBudget << ")</span></p>"
         << "</div></body></html>";
}
