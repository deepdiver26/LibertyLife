#include "../include/FootpathDB.h"
#include "../include/OverDrive_VEH.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <queue>
#include <unordered_map>

namespace {
    template <typename T>
    bool SafeReadPathMemRaw(uintptr_t addr, T& outVal) {
        __try {
            outVal = *reinterpret_cast<const volatile T*>(addr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    template <typename T>
    bool SafeReadPathMem(uintptr_t addr, T& outVal) {
        OverDriveVEH::ScopedMemoryProbe probe;
        return SafeReadPathMemRaw(addr, outVal);
    }

    template <typename T>
    bool SafeWritePathMemRaw(uintptr_t addr, T val) {
        __try {
            *reinterpret_cast<volatile T*>(addr) = val;
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    template <typename T>
    bool SafeWritePathMem(uintptr_t addr, T val) {
        OverDriveVEH::ScopedMemoryProbe probe;
        return SafeWritePathMemRaw(addr, val);
    }

    IslandID ClassifyIsland2D(float x, float y) {
        (void)y;
        if (x >= 550.0f) return ISLAND_PORTLAND;
        if (x >= -450.0f) return ISLAND_STAUNTON;
        return ISLAND_SHORESIDE;
    }
}

void FootpathDB::Clear() {
    m_nodes.clear();
    m_idToIndex.clear();
    m_stats = FootpathDBStats{};
}

void FootpathDB::AddNode(const FootpathNode& node) {
    if (node.nodeId < 0) return;
    if (static_cast<size_t>(node.nodeId) >= m_idToIndex.size()) {
        m_idToIndex.resize(static_cast<size_t>(node.nodeId) + 1, -1);
    }
    int32_t existing = m_idToIndex[static_cast<size_t>(node.nodeId)];
    if (existing >= 0) {
        m_nodes[static_cast<size_t>(existing)] = node;
    } else {
        m_idToIndex[static_cast<size_t>(node.nodeId)] = static_cast<int32_t>(m_nodes.size());
        m_nodes.push_back(node);
        m_stats.totalFootpathNodes = m_nodes.size();
    }
}

void FootpathDB::AddUndirectedEdge(int32_t nodeA, int32_t nodeB, FootpathLinkType type) {
    if (nodeA < 0 || nodeB < 0) return;
    if (static_cast<size_t>(nodeA) >= m_idToIndex.size() || static_cast<size_t>(nodeB) >= m_idToIndex.size()) return;
    int32_t idxA = m_idToIndex[static_cast<size_t>(nodeA)];
    int32_t idxB = m_idToIndex[static_cast<size_t>(nodeB)];
    if (idxA < 0 || idxB < 0) return;

    FootpathNode& a = m_nodes[static_cast<size_t>(idxA)];
    FootpathNode& b = m_nodes[static_cast<size_t>(idxB)];
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dist = std::sqrt(dx * dx + dy * dy);

    a.edges.push_back({ nodeB, type, dist });
    b.edges.push_back({ nodeA, type, dist });

    if (type == LINK_SIDEWALK) m_stats.sidewalkLinks++;
    else if (type == LINK_CROSSWALK_LIGHT) m_stats.lightCrossLinks++;
    else m_stats.blockedJaywalkLinks++;
}

bool FootpathDB::BuildFromMemory(uintptr_t thePathsAddr) {
    Clear();
    if (thePathsAddr == 0) return false;

    int32_t numNodes = 0;
    int32_t numCarNodes = 0;
    if (!SafeReadPathMem(thePathsAddr + OFF_NUM_NODES, numNodes) ||
        !SafeReadPathMem(thePathsAddr + OFF_NUM_CAR_NODES, numCarNodes)) {
        return false;
    }
    if (numNodes <= numCarNodes || numNodes > 8192 || numCarNodes < 0) {
        return false;
    }

    m_idToIndex.assign(static_cast<size_t>(numNodes), -1);
    m_nodes.reserve(static_cast<size_t>(numNodes - numCarNodes));

    // Pass 1: Read all real footpath nodes (indices m_numCarNodes .. m_numNodes - 1)
    for (int32_t id = numCarNodes; id < numNodes; ++id) {
        uintptr_t nAddr = thePathsAddr + static_cast<uintptr_t>(id) * PATH_NODE_STRIDE;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        uint8_t flags = 0;
        if (!SafeReadPathMem(nAddr + 0x00, x) ||
            !SafeReadPathMem(nAddr + 0x04, y) ||
            !SafeReadPathMem(nAddr + 0x08, z) ||
            !SafeReadPathMem(nAddr + 0x1B, flags)) {
            continue;
        }
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) continue;
        if (x < -3000.0f || x > 3000.0f || y < -3000.0f || y > 3000.0f) continue;

        FootpathNode node;
        node.nodeId = id;
        node.island = ClassifyIsland2D(x, y);
        node.x = x;
        node.y = y;
        node.z = z;
        node.rawFlags = flags;

        m_idToIndex[static_cast<size_t>(id)] = static_cast<int32_t>(m_nodes.size());
        m_nodes.push_back(std::move(node));
    }

    // Pass 2: Read all footpath links & classify Sidewalk vs Designated Traffic-Light Crosswalk vs Forbidden Jaywalk
    for (auto& node : m_nodes) {
        uintptr_t nAddr = thePathsAddr + static_cast<uintptr_t>(node.nodeId) * PATH_NODE_STRIDE;
        int16_t firstLink = -1;
        int8_t numLinks = 0;
        if (!SafeReadPathMem(nAddr + 0x18, firstLink) ||
            !SafeReadPathMem(nAddr + 0x1A, numLinks) ||
            firstLink < 0 || numLinks <= 0 || numLinks > 16) {
            continue;
        }

        for (int8_t k = 0; k < numLinks; ++k) {
            int32_t linkIdx = static_cast<int32_t>(firstLink) + k;
            if (linkIdx < 0 || linkIdx >= 10260) continue;

            int16_t targetId = -1;
            uint8_t connFlags = 0;
            if (!SafeReadPathMem(thePathsAddr + OFF_CONNECTED_NODES + static_cast<uintptr_t>(linkIdx) * 2, targetId) ||
                !SafeReadPathMem(thePathsAddr + OFF_CONNECTION_FLAGS + static_cast<uintptr_t>(linkIdx), connFlags)) {
                continue;
            }
            if (targetId < numCarNodes || targetId >= numNodes) continue;
            const int32_t tIdx = m_idToIndex[static_cast<size_t>(targetId)];
            if (tIdx < 0) continue;

            const bool crossesRoad = (connFlags & CONN_FLAG_CROSSES_ROAD) != 0;
            const bool hasLight    = (connFlags & CONN_FLAG_TRAFFIC_LIGHT) != 0;
            FootpathLinkType linkType = LINK_SIDEWALK;
            if (crossesRoad) {
                linkType = hasLight ? LINK_CROSSWALK_LIGHT : LINK_JAYWALK_ROAD;
            }

            const FootpathNode& targetNode = m_nodes[static_cast<size_t>(tIdx)];
            const float dx = targetNode.x - node.x;
            const float dy = targetNode.y - node.y;
            node.edges.push_back({ targetId, linkType, std::sqrt(dx * dx + dy * dy) });

            if (linkType == LINK_SIDEWALK) m_stats.sidewalkLinks++;
            else if (linkType == LINK_CROSSWALK_LIGHT) m_stats.lightCrossLinks++;
            else m_stats.blockedJaywalkLinks++;
        }
    }

    m_stats.totalFootpathNodes = m_nodes.size();
    return !m_nodes.empty();
}

size_t FootpathDB::PurgeLiveJaywalkLinks(uintptr_t thePathsAddr) {
    if (thePathsAddr == 0 || m_nodes.empty()) return 0;

    int32_t numNodes = 0;
    int32_t numCarNodes = 0;
    if (!SafeReadPathMem(thePathsAddr + OFF_NUM_NODES, numNodes) ||
        !SafeReadPathMem(thePathsAddr + OFF_NUM_CAR_NODES, numCarNodes) ||
        numNodes <= numCarNodes || numNodes > 8192 || numCarNodes < 0) {
        return 0;
    }

    size_t purged = 0;
    for (const auto& node : m_nodes) {
        uintptr_t nAddr = thePathsAddr + static_cast<uintptr_t>(node.nodeId) * PATH_NODE_STRIDE;
        int16_t firstLink = -1;
        int8_t numLinks = 0;
        if (!SafeReadPathMem(nAddr + 0x18, firstLink) ||
            !SafeReadPathMem(nAddr + 0x1A, numLinks) ||
            firstLink < 0 || numLinks <= 1 || numLinks > 16) {
            continue;
        }

        int8_t keepCount = 0;
        int16_t keptTargets[16] = {};
        uint8_t keptFlags[16] = {};
        bool changed = false;

        for (int8_t k = 0; k < numLinks; ++k) {
            int32_t linkIdx = static_cast<int32_t>(firstLink) + k;
            if (linkIdx < 0 || linkIdx >= 10260) continue;

            int16_t targetId = -1;
            uint8_t connFlags = 0;
            if (!SafeReadPathMem(thePathsAddr + OFF_CONNECTED_NODES + static_cast<uintptr_t>(linkIdx) * 2, targetId) ||
                !SafeReadPathMem(thePathsAddr + OFF_CONNECTION_FLAGS + static_cast<uintptr_t>(linkIdx), connFlags)) {
                continue;
            }

            const bool crossesRoad = (connFlags & CONN_FLAG_CROSSES_ROAD) != 0;
            const bool hasLight    = (connFlags & CONN_FLAG_TRAFFIC_LIGHT) != 0;
            if (crossesRoad && !hasLight && targetId >= numCarNodes && targetId < numNodes) {
                changed = true;
                ++purged;
                continue; // Strip mid-block jaywalk edge from live ThePaths!
            }
            keptTargets[keepCount] = targetId;
            keptFlags[keepCount]   = connFlags;
            ++keepCount;
        }

        // Keep at least 1 edge if all edges were jaywalks to avoid stranding a node completely
        if (changed && keepCount >= 1) {
            for (int8_t k = 0; k < keepCount; ++k) {
                int32_t linkIdx = static_cast<int32_t>(firstLink) + k;
                SafeWritePathMem(thePathsAddr + OFF_CONNECTED_NODES + static_cast<uintptr_t>(linkIdx) * 2, keptTargets[k]);
                SafeWritePathMem(thePathsAddr + OFF_CONNECTION_FLAGS + static_cast<uintptr_t>(linkIdx), keptFlags[k]);
            }
            SafeWritePathMem(nAddr + 0x1A, keepCount);
        }
    }

    m_stats.liveJaywalkLinksPurged = purged;
    return purged;
}

const FootpathNode* FootpathDB::GetNode(int32_t nodeId) const {
    if (nodeId < 0 || static_cast<size_t>(nodeId) >= m_idToIndex.size()) return nullptr;
    int32_t idx = m_idToIndex[static_cast<size_t>(nodeId)];
    if (idx < 0 || static_cast<size_t>(idx) >= m_nodes.size()) return nullptr;
    return &m_nodes[static_cast<size_t>(idx)];
}

FootpathLinkType FootpathDB::GetLinkType(int32_t fromNode, int32_t toNode) const {
    const FootpathNode* n = GetNode(fromNode);
    if (!n) return LINK_JAYWALK_ROAD;
    for (const auto& edge : n->edges) {
        if (edge.targetNodeId == toNode) {
            return edge.type;
        }
    }
    return LINK_JAYWALK_ROAD; // Unmapped hop across disconnected footpaths is rejected
}

bool FootpathDB::RunSafeBFS(int32_t startId, int32_t goalId, std::vector<int32_t>& outPath) const {
    outPath.clear();
    if (!GetNode(startId) || !GetNode(goalId)) return false;
    if (startId == goalId) {
        outPath.push_back(startId);
        return true;
    }

    std::queue<int32_t> q;
    std::unordered_map<int32_t, int32_t> parent;
    q.push(startId);
    parent[startId] = startId;

    constexpr size_t MAX_VISITED = 256; // Bounded per-query search for zero FPS hit
    bool found = false;
    while (!q.empty() && parent.size() < MAX_VISITED) {
        int32_t cur = q.front();
        q.pop();
        const FootpathNode* curNode = GetNode(cur);
        if (!curNode) continue;
        for (const auto& edge : curNode->edges) {
            if (edge.type == LINK_JAYWALK_ROAD) continue; // Strictly reject mid-block road crossings!
            if (parent.find(edge.targetNodeId) != parent.end()) continue;
            parent[edge.targetNodeId] = cur;
            if (edge.targetNodeId == goalId) {
                found = true;
                break;
            }
            q.push(edge.targetNodeId);
        }
        if (found) break;
    }

    if (!found) return false;
    for (int32_t v = goalId; v != startId; v = parent[v]) {
        outPath.push_back(v);
    }
    outPath.push_back(startId);
    std::reverse(outPath.begin(), outPath.end());
    return true;
}

bool FootpathDB::ValidateAndReroutePath(
    const std::vector<int32_t>& submittedPathX,
    std::vector<int32_t>& outSafePath,
    bool& outWasRerouted)
{
    outSafePath.clear();
    outWasRerouted = false;
    m_stats.pathsValidated++;

    if (submittedPathX.empty()) return false;
    if (submittedPathX.size() == 1) {
        outSafePath = submittedPathX;
        return true;
    }

    bool valid = true;
    for (size_t i = 0; i + 1 < submittedPathX.size(); ++i) {
        if (GetLinkType(submittedPathX[i], submittedPathX[i + 1]) == LINK_JAYWALK_ROAD) {
            valid = false;
            break;
        }
    }

    if (valid) {
        outSafePath = submittedPathX;
        return true;
    }

    // Reject path X and reroute strictly along Sidewalk + Designated Traffic-Light Crosswalk edges
    m_stats.pathsRejected++;
    if (RunSafeBFS(submittedPathX.front(), submittedPathX.back(), outSafePath)) {
        outWasRerouted = true;
        m_stats.pathsRerouted++;
        return true;
    }

    // Fallback: route toward the nearest traffic-light crossing from start node
    const FootpathNode* startNode = GetNode(submittedPathX.front());
    if (startNode) {
        int32_t crossId = FindNearestLightCrossing(startNode->x, startNode->y, 120.0f);
        if (crossId >= 0 && RunSafeBFS(submittedPathX.front(), crossId, outSafePath)) {
            outWasRerouted = true;
            m_stats.pathsRerouted++;
            return true;
        }
    }

    return false;
}

int32_t FootpathDB::FindNearestNode(float x, float y, float maxRadiusMeters) const {
    int32_t bestId = -1;
    float bestDistSq = maxRadiusMeters * maxRadiusMeters;
    for (const auto& n : m_nodes) {
        float dx = n.x - x, dy = n.y - y;
        float dSq = dx * dx + dy * dy;
        if (dSq <= bestDistSq) {
            bestDistSq = dSq;
            bestId = n.nodeId;
        }
    }
    return bestId;
}

int32_t FootpathDB::FindNearestLightCrossing(float x, float y, float maxRadiusMeters) const {
    int32_t bestId = -1;
    float bestDistSq = maxRadiusMeters * maxRadiusMeters;
    for (const auto& n : m_nodes) {
        bool hasLightEdge = false;
        for (const auto& e : n.edges) {
            if (e.type == LINK_CROSSWALK_LIGHT) {
                hasLightEdge = true;
                break;
            }
        }
        if (!hasLightEdge) continue;
        float dx = n.x - x, dy = n.y - y;
        float dSq = dx * dx + dy * dy;
        if (dSq <= bestDistSq) {
            bestDistSq = dSq;
            bestId = n.nodeId;
        }
    }
    return bestId;
}

bool FootpathDB::ResolveSafeDestinationStep(
    float startX, float startY,
    float destX, float destY,
    float& outStepX, float& outStepY, float& outStepZ)
{
    int32_t startId = FindNearestNode(startX, startY, 20.0f);
    int32_t goalId  = FindNearestNode(destX, destY, 120.0f);
    if (startId < 0 || goalId < 0) return false;

    std::vector<int32_t> submittedX = { startId, goalId };
    std::vector<int32_t> safePath;
    bool rerouted = false;
    if (!ValidateAndReroutePath(submittedX, safePath, rerouted) || safePath.empty()) {
        return false;
    }

    int32_t stepId = (safePath.size() >= 2) ? safePath[1] : safePath[0];
    // Never issue a straight-line GOTO_AREA_ON_FOOT step across a road/crosswalk from off-node
    if (stepId != startId && GetLinkType(startId, stepId) != LINK_SIDEWALK) {
        return false;
    }
    const FootpathNode* stepNode = GetNode(stepId);
    if (!stepNode) return false;

    outStepX = stepNode->x;
    outStepY = stepNode->y;
    outStepZ = stepNode->z;
    return true;
}

bool FootpathDB::SaveToCSV(const std::string& csvPath) const {
    std::ofstream out(csvPath, std::ios::trunc);
    if (!out.is_open()) return false;

    out << "NodeID,Island,X,Y,Z,Degree,SidewalkLinks,LightCrossLinks,BlockedJaywalkLinks\n";
    out << std::fixed << std::setprecision(2);
    for (const auto& n : m_nodes) {
        size_t sw = 0, lt = 0, jw = 0;
        for (const auto& e : n.edges) {
            if (e.type == LINK_SIDEWALK) ++sw;
            else if (e.type == LINK_CROSSWALK_LIGHT) ++lt;
            else ++jw;
        }
        out << n.nodeId << ","
            << GetIslandName(n.island) << ","
            << n.x << "," << n.y << "," << n.z << ","
            << n.edges.size() << "," << sw << "," << lt << "," << jw << "\n";
    }
    return true;
}
