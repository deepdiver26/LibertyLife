#pragma once

#include "AABBCorridor.h"
#include <cstdint>
#include <string>
#include <vector>

enum FootpathLinkType : uint8_t {
    LINK_SIDEWALK        = 0, // Safe continuous footpath link
    LINK_CROSSWALK_LIGHT = 1, // Designated traffic-light / zebra crossing (flags & 0x01 && flags & 0x02)
    LINK_JAYWALK_ROAD    = 2  // Mid-block road crossing without traffic light (FORBIDDEN)
};

struct FootpathEdge {
    int32_t targetNodeId = -1;
    FootpathLinkType type = LINK_SIDEWALK;
    float lengthMeters = 0.0f;
};

struct FootpathNode {
    int32_t nodeId = -1;
    IslandID island = ISLAND_PORTLAND;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    uint8_t rawFlags = 0;
    std::vector<FootpathEdge> edges;
};

struct FootpathDBStats {
    size_t totalFootpathNodes = 0;
    size_t sidewalkLinks = 0;
    size_t lightCrossLinks = 0;
    size_t blockedJaywalkLinks = 0;
    uint64_t pathsValidated = 0;
    uint64_t pathsRejected = 0;
    uint64_t pathsRerouted = 0;
    size_t liveJaywalkLinksPurged = 0;
};

class FootpathDB {
public:
    // GTA III v1.1 CPathFind offsets inside ThePaths (0x008F690C)
    static constexpr uintptr_t PATH_NODE_STRIDE        = 0x20;
    static constexpr uintptr_t OFF_CONNECTED_NODES     = 0x03434A;
    static constexpr uintptr_t OFF_CONNECTION_FLAGS    = 0x03E39A;
    static constexpr uintptr_t OFF_NUM_NODES           = 0x045BD8;
    static constexpr uintptr_t OFF_NUM_CAR_NODES       = 0x045BDC;
    static constexpr uint8_t   CONN_FLAG_CROSSES_ROAD  = 0x01;
    static constexpr uint8_t   CONN_FLAG_TRAFFIC_LIGHT = 0x02;

    FootpathDB() = default;

    void Clear();

    // Manually add node/edge (used by automated tests & offline builders)
    void AddNode(const FootpathNode& node);
    void AddUndirectedEdge(int32_t nodeA, int32_t nodeB, FootpathLinkType type);

    // Extracts the real GTA III footpath network straight from CPathFind ThePaths
    bool BuildFromMemory(uintptr_t thePathsAddr);

    // Removes mid-block jaywalk edges (CrossesRoad && !TrafficLight) from live ThePaths so native wanderers never cross mid-block
    size_t PurgeLiveJaywalkLinks(uintptr_t thePathsAddr);

    // Submits a candidate path X; rejects & reroutes over sidewalk + traffic-light crossings if any link jaywalks
    bool ValidateAndReroutePath(
        const std::vector<int32_t>& submittedPathX,
        std::vector<int32_t>& outSafePath,
        bool& outWasRerouted);

    // Finds the nearest footpath node (or designated traffic-light crossing node) to (x, y)
    int32_t FindNearestNode(float x, float y, float maxRadiusMeters = 80.0f) const;
    int32_t FindNearestLightCrossing(float x, float y, float maxRadiusMeters = 120.0f) const;

    // Convenience: returns the next safe waypoint step from (startX, startY) toward (destX, destY)
    bool ResolveSafeDestinationStep(
        float startX, float startY,
        float destX, float destY,
        float& outStepX, float& outStepY, float& outStepZ);

    const FootpathNode* GetNode(int32_t nodeId) const;
    const FootpathDBStats& GetStats() const { return m_stats; }
    bool IsBuilt() const { return !m_nodes.empty(); }

    // Exports human-readable CSV alongside 2DPedDB
    bool SaveToCSV(const std::string& csvPath) const;

private:
    FootpathLinkType GetLinkType(int32_t fromNode, int32_t toNode) const;
    bool RunSafeBFS(int32_t startId, int32_t goalId, std::vector<int32_t>& outPath) const;

    std::vector<FootpathNode> m_nodes;
    std::vector<int32_t> m_idToIndex; // Maps GTA III nodeId -> index in m_nodes (-1 if absent)
    FootpathDBStats m_stats{};
};
