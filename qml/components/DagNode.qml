// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import "DagGeometry.js" as DagGeometry

Item {
    id: nodeRoot
    Accessible.role: Accessible.Button
    Accessible.name: nodeRoot.nodeData.label || ""
    Accessible.description: nodeRoot.nodeData.type || ""
    Accessible.selectable: true
    Accessible.selected: nodeRoot.isSelected
    objectName: "dagNode_" + (nodeData.id || "")

    property var nodeData: ({})
    property bool isSelected: false
    // How many output ports to draw: fixed at 2 for a Condition (true/false),
    // grown by DagCanvas for a Fork as edges are added to it (see
    // DagCanvas.outputPortCountFor), always 1 for every other node type.
    property int outputPortCount: 1
    // This node's own entries from PipelineValidation.computeProblems() (see
    // DagCanvas.problemsForNode()). Empty when the node has no live problems.
    property var problems: []

    // Keeps nodes hit-testing/painting above edges regardless of which
    // Repeater instantiated its delegate items more recently.
    z: 1

    signal selectRequested()
    signal outputPortClicked(int portIndex)
    signal inputPortClicked()
    signal dragPositionChanged(string nodeId, real x, real y)
    signal dragEnded(string nodeId)

    readonly property bool isTrigger: nodeData.type === "trigger_root"
    readonly property bool isCondition: nodeData.type === "condition"

    // A Transport node's destination type (s3, email, ...), looked up live so
    // it follows edits to the destination. Empty when the node has no
    // destination or the destination isn't in DestinationModel.
    readonly property string destinationType: {
        // Reading count re-evaluates this when destinations are loaded or change.
        if (DestinationModel.count < 0 || nodeData.type !== "transport") return ""
        const id = (nodeData.config && nodeData.config.destination_id) || ""
        if (id === "") return ""
        return DestinationModel.destinationById(id).destType || ""
    }

    x: nodeData.x !== undefined ? nodeData.x : 0
    y: nodeData.y !== undefined ? nodeData.y : 0

    width: DagGeometry.nodeWidth
    height: DagGeometry.nodeHeight(outputPortCount)

    readonly property color typeColor: {
        switch (nodeData.type) {
        case "trigger_root":   return Theme.accent
        case "action":         return "#4a9eed"
        case "device_control": return "#9c6fe4"
        case "transport":      return Theme.success
        case "condition":      return Theme.warning
        case "fork":           return "#e46f9c"
        default:               return Theme.textSecondary
        }
    }

    readonly property string typeLabel: {
        switch (nodeData.type) {
        case "trigger_root":   return "Trigger"
        case "action":         return "Action"
        case "device_control": return "Device control"
        case "transport":      return "Transport"
        case "condition":      return "Condition"
        case "fork":           return "Fork"
        default:               return nodeData.type || ""
        }
    }

    // target: null since we manually compensate activeTranslation for canvas zoom below.
    DragHandler {
        id: dragger
        target: null

        property real startX: 0
        property real startY: 0

        onActiveChanged: {
            if (active) {
                startX = nodeRoot.x
                startY = nodeRoot.y
            } else {
                const id = nodeRoot.nodeData.id
                const x = nodeRoot.x
                const y = nodeRoot.y
                // moveNode() rebuilds the node Repeater, destroying this item,
                // so it has to come after the last signal this item emits.
                nodeRoot.dragEnded(id)
                PipelineGraphModel.moveNode(id, x, y)
            }
        }

        onActiveTranslationChanged: {
            if (!active)
                return
            const s = (nodeRoot.parent && nodeRoot.parent.scale > 0)
                    ? nodeRoot.parent.scale : 1.0
            nodeRoot.x = startX + activeTranslation.x / s
            nodeRoot.y = startY + activeTranslation.y / s
            // Reporting via a signal (rather than PipelineGraphModel.moveNode())
            // avoids emitting nodesChanged() on every drag frame, which would
            // otherwise reset the whole node Repeater (including this item)
            // mid-drag, since QML treats a reassigned QVariantList as a new model.
            nodeRoot.dragPositionChanged(nodeRoot.nodeData.id, nodeRoot.x, nodeRoot.y)
        }
    }

    TapHandler {
        onTapped: nodeRoot.selectRequested()
    }

    Rectangle {
        id: card
        anchors.fill: parent
        radius: Theme.radiusS
        color: Theme.surfaceCard
        border.color: nodeRoot.isSelected ? Theme.accent : Theme.border
        border.width: nodeRoot.isSelected ? 2 : 1

        Rectangle {
            id: headerStrip
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: 24
            color: nodeRoot.typeColor
            radius: Theme.radiusS

            /* Square off the bottom corners of the strip */
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: Theme.radiusS
                color: parent.color
            }

            Row {
                anchors {
                    left: parent.left; leftMargin: Theme.spaceS
                    verticalCenter: parent.verticalCenter
                }
                spacing: Theme.spaceXs

                Rectangle {
                    width: 7; height: 7; radius: 4
                    color: Qt.rgba(1, 1, 1, 0.65)
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    text: (nodeRoot.nodeData.label && nodeRoot.nodeData.label.length > 0)
                          ? nodeRoot.nodeData.label : nodeRoot.typeLabel
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.Medium
                    color: "white"
                    elide: Text.ElideRight
                    width: headerStrip.width - Theme.spaceS * 2 - 7 - Theme.spaceXs
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        Text {
            id: typeCaption
            anchors {
                left: parent.left; leftMargin: Theme.spaceS
                bottom: parent.bottom; bottomMargin: 7
            }
            text: nodeRoot.typeLabel
            font.pixelSize: Theme.fontXs
            color: Theme.textDisabled
        }

        TypeChip {
            objectName: "dagNodeTypeChip_" + (nodeRoot.nodeData.id || "")
            visible: nodeRoot.destinationType !== ""
            type: nodeRoot.destinationType
            anchors {
                right: parent.right; rightMargin: Theme.spaceS
                verticalCenter: typeCaption.verticalCenter
            }
        }

        Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }
    }

    // Real-time problem indicator (see DagCanvas.problemsForNode): red for
    // anything that would stop the pipeline running, amber for a node that's
    // not wired up yet.
    Rectangle {
        id: problemBadge
        objectName: "dagNodeProblemBadge_" + (nodeRoot.nodeData.id || "")
        visible: nodeRoot.problems.length > 0
        width: 12; height: 12; radius: 6
        anchors { right: card.right; top: card.top; rightMargin: -3; topMargin: -3 }
        color: nodeRoot.problems.some((p) => p.severity === "error") ? Theme.error : Theme.warning
        border.color: Theme.surface
        border.width: 1

        MouseArea {
            id: badgeHover
            anchors.fill: parent
            hoverEnabled: true
        }

        ToolTip {
            visible: badgeHover.containsMouse
            text: nodeRoot.problems.map((p) => p.message).join("\n")
            delay: 300
        }
    }

    Rectangle {
        id: inputPort
        objectName: "dagNodeInputPort_" + (nodeRoot.nodeData.id || "")
        visible: !nodeRoot.isTrigger
        width: 10; height: 10; radius: 5
        x: -5
        y: (nodeRoot.height - height) / 2
        color: Theme.surface
        border.color: nodeRoot.typeColor
        border.width: 2

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.CrossCursor
            onClicked: nodeRoot.inputPortClicked()
        }
    }

    Repeater {
        model: nodeRoot.outputPortCount

        delegate: Rectangle {
            id: port
            required property int index
            objectName: "dagNodeOutputPort_" + (nodeRoot.nodeData.id || "") + "_" + index

            width: 10; height: 10; radius: 5
            x: nodeRoot.width - 5
            y: DagGeometry.outputPortY(index, nodeRoot.outputPortCount) - height / 2
            color: Theme.surface
            border.color: nodeRoot.typeColor
            border.width: 2

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.CrossCursor
                onClicked: nodeRoot.outputPortClicked(port.index)
            }

            // Names a Condition's branches, which are otherwise told apart
            // only by edge colour. Sits above the true port and below the
            // false port, so it stays clear of the edge leaving each one.
            Text {
                objectName: "dagNodePortLabel_" + (nodeRoot.nodeData.id || "") + "_" + port.index
                visible: nodeRoot.isCondition
                text: port.index === 0 ? qsTr("True") : qsTr("False")
                font.pixelSize: Theme.fontXs
                color: port.index === 0 ? Theme.accent : Theme.textSecondary
                x: parent.width + Theme.spaceXs
                y: port.index === 0 ? -height : parent.height
            }
        }
    }

    // Port positions in the parent (world) item's coordinate space, for DagCanvas to draw edges.
    function inputPortPos() {
        return mapToItem(nodeRoot.parent, 0, DagGeometry.inputPortY(nodeRoot.outputPortCount))
    }

    function outputPortPos(index) {
        const portCenterY = DagGeometry.outputPortY(index, nodeRoot.outputPortCount)
        return mapToItem(nodeRoot.parent, nodeRoot.width, portCenterY)
    }
}
