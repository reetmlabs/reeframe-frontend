// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Transcode offers only the codecs the backend encodes (H.264 and AV1), and
// transcode and merge_clips write only MP4.
TestCase {
    id: testCase
    name: "NodeConfigPanelVideoFormats"
    width: 400
    height: 600
    visible: true
    when: windowShown

    property string testNodeId: ""

    readonly property var testNodeData: {
        const _ = PipelineGraphModel.nodes
        return testNodeId === "" ? ({}) : PipelineGraphModel.nodeById(testNodeId)
    }

    NodeConfigPanel {
        id: panel
        width: 400
        height: 600
        nodeData: testCase.testNodeData
    }

    function cleanup() {
        if (testNodeId !== "")
            PipelineGraphModel.removeNode(testNodeId);
        testNodeId = "";
    }

    function combo(name) {
        const c = findChild(panel, name);
        verify(c !== null, name + " not found");
        return c;
    }

    function test_transcodeOffersH264AndAv1InMp4() {
        testNodeId = PipelineGraphModel.addNode("action", 0, 0);
        panel.commitActionType("transcode");

        compare(JSON.stringify(combo("nodeConfigTranscodeCodecCombo").model), '["H.264","AV1"]');
        compare(JSON.stringify(combo("nodeConfigTranscodeFormatCombo").model), '["mp4"]');

        combo("nodeConfigTranscodeCodecCombo").currentIndex = 1;
        panel.commitConfig();
        const cfg = PipelineGraphModel.nodeById(testNodeId).config;
        compare(cfg.codec, "av1");
        compare(cfg.output_format, "mp4");
    }

    function test_mergeClipsWritesMp4() {
        testNodeId = PipelineGraphModel.addNode("action", 0, 0);
        panel.commitActionType("merge_clips");

        compare(JSON.stringify(combo("nodeConfigMergeClipsFormatCombo").model), '["mp4"]');
        panel.commitConfig();
        compare(PipelineGraphModel.nodeById(testNodeId).config.output_format, "mp4");
    }
}
