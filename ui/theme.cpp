#include "ui/theme.h"

#include <QApplication>
#include <QFont>
#include "ui/i18n.h"

namespace
{
    bool gDarkTheme = true;

    QString darkStyleSheet()
    {
        return QString::fromLatin1(R"(
QMainWindow, QWidget#appRoot {
    background: #1f1f1f;
}

QWidget#tabPage, QWidget#settingsPage {
    background: transparent;
}

QScrollArea {
    background: transparent;
    border: none;
}

QScrollArea > QWidget > QWidget {
    background: transparent;
}

QFrame#panelCard, QFrame#surfaceCard {
    background: #2a2a2a;
    border: 1px solid #3d3d3d;
    border-radius: 7px;
}

QFrame#plotCard {
    background: #242424;
    border: 1px solid #3a3a3a;
    border-radius: 8px;
}

QFrame#playbackInfoBar {
    background: #303030;
    border: 1px solid #444444;
    border-radius: 5px;
}

QTabWidget#mainTabs {
    background: transparent;
    border: none;
}

QTabWidget#mainTabs::pane {
    background: #242424;
    border: 1px solid #3a3a3a;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#mainTabs QTabBar {
    background: transparent;
}

QTabWidget#mainTabs QTabBar::tab {
    background: #303030;
    color: #dedede;
    border: 1px solid #474747;
    border-radius: 4px;
    padding: 4px 10px;
    margin-right: 6px;
    margin-bottom: 4px;
}

QTabWidget#mainTabs QTabBar::tab:selected {
    background: #303030;
    color: #dedede;
    border: 2px solid #9a9a9a;
    padding: 3px 9px;
}

QTabWidget#mainTabs QTabBar::tab:hover {
    background: #3c3c3c;
    border-color: #9a9a9a;
    color: #f7f7f7;
}

QTabWidget#mainTabs QTabBar::tab:selected:hover {
    background: #303030;
    color: #dedede;
    border: 2px solid #9a9a9a;
}

#deviceTabs {
    background: transparent;
    border: none;
}

#deviceTabs QTabBar {
    background: transparent;
}

#deviceTabs QTabBar::tab {
    background: #303030;
    color: #dedede;
    border: 1px solid #474747;
    border-radius: 4px;
    padding: 2px 3px;
    margin-right: 2px;
    margin-bottom: 4px;
    font-size: 12px;
}

#deviceTabs QTabBar::tab:selected {
    background: #303030;
    color: #dedede;
    border: 2px solid #9a9a9a;
    padding: 1px 2px;
}

#deviceTabs QTabBar::tab:hover {
    background: #3c3c3c;
    border-color: #9a9a9a;
    color: #f7f7f7;
}

#deviceTabs QTabBar::tab:selected:hover {
    background: #303030;
    color: #dedede;
    border: 2px solid #9a9a9a;
}

QTabWidget#spectrumTabs {
    background: transparent;
    border: none;
}

QTabWidget#spectrumTabs::pane {
    background: #242424;
    border: 1px solid #3a3a3a;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#spectrumTabs QTabBar {
    background: transparent;
}

QTabWidget#spectrumTabs QTabBar::tab {
    background: #1f1f1f;
    color: #a8a8a8;
    border: 1px solid #3a3a3a;
    border-radius: 4px;
    padding: 4px 14px;
    margin-right: 6px;
    margin-bottom: 6px;
}

QTabWidget#spectrumTabs QTabBar::tab:selected {
    background: #3a3a3a;
    color: #f0f0f0;
    border-color: #8a8a8a;
    font-weight: 600;
}

QTabWidget#spectrumTabs QTabBar::tab:hover {
    background: #2d2d2d;
    color: #f0f0f0;
}

QTabWidget#spectrumTabs QTabBar::tab:selected:hover {
    background: #3a3a3a;
}

QFrame#panelAccent {
    background: #9a9a9a;
    border: none;
    border-radius: 2px;
}

QLabel {
    color: #d8d8d8;
    background: transparent;
}

QLabel#panelTitle {
    color: #f2f2f2;
    font-size: 13px;
    font-weight: 600;
}

QLabel[role="hint"] {
    color: #9a9a9a;
    font-size: 12px;
}

QToolButton#panelHelp {
    background: #333333;
    color: #c8c8c8;
    border: 1px solid #4a4a4a;
    border-radius: 6px;
    font-size: 11px;
    font-weight: 600;
    padding: 0;
}

QToolButton#panelHelp:hover {
    background: #3c3c3c;
    border-color: #7a7a7a;
}

QToolButton#panelCollapse {
    background: transparent;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 0;
}

QToolButton#panelCollapse:hover {
    background: #3c3c3c;
    border-color: #5a5a5a;
}

QLabel[role="status"] {
    color: #b5b5b5;
}

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: #242424;
    color: #e2e2e2;
    border: 1px solid #464646;
    border-radius: 4px;
    padding: 3px 6px;
    min-height: 17px;
    selection-background-color: #6e6e6e;
    selection-color: #ffffff;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #a0a0a0;
}

QSpinBox, QDoubleSpinBox {
    padding-right: 19px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    background: #303030;
    border-left: 1px solid #464646;
    border-top-right-radius: 4px;
}

QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    background: #303030;
    border-left: 1px solid #464646;
    border-top: 1px solid #3a3a3a;
    border-bottom-right-radius: 4px;
}

QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #3c3c3c;
}

QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
    image: url(:/icons/spin_up_dark.svg);
    width: 8px;
    height: 8px;
}

QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
    image: url(:/icons/spin_down_dark.svg);
    width: 8px;
    height: 8px;
}

QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled {
    background: #282828;
    color: #7d7d7d;
    border-color: #383838;
}

QComboBox {
    border-radius: 4px;
    padding-right: 24px;
}

QComboBox::drop-down {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 20px;
    background: #303030;
    border: none;
    border-left: 1px solid #464646;
    border-top-right-radius: 4px;
    border-bottom-right-radius: 4px;
}

QComboBox::drop-down:hover {
    background: #3c3c3c;
}

QComboBox::down-arrow {
    image: url(:/icons/spin_down_dark.svg);
    width: 8px;
    height: 8px;
}

QComboBox QAbstractItemView {
    background: #2a2a2a;
    color: #e2e2e2;
    border: 1px solid #464646;
    border-radius: 4px;
    padding: 4px;
    selection-background-color: #3c3c3c;
    selection-color: #ffffff;
    outline: 0;
}

QListWidget#comboPopupList {
    background: transparent;
    color: #e2e2e2;
    border: none;
    outline: 0;
    padding: 2px;
}

QListWidget#comboPopupList::item {
    padding: 5px 10px;
    border-radius: 4px;
}

QListWidget#comboPopupList::item:selected {
    background: #3c3c3c;
    color: #ffffff;
}

QFrame#comboSubmenuPanel {
    background: transparent;
    border: none;
    border-left: 1px solid #3c3c3c;
}

QPushButton[channelOption="true"] {
    background: transparent;
    color: #e2e2e2;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 2px 4px;
    min-width: 24px;
    min-height: 16px;
}

QPushButton[channelOption="true"]:hover {
    background: #3c3c3c;
    border-color: #666666;
    color: #f7f7f7;
}

QPushButton[channelOption="true"]:pressed {
    background: #232323;
}

QPushButton[channelOption="true"]:checked {
    background: #6e6e6e;
    border-color: #888888;
    color: #ffffff;
    font-weight: 600;
}

QPushButton {
    background: #303030;
    color: #dedede;
    border: 1px solid #474747;
    border-radius: 4px;
    padding: 4px 10px;
    min-height: 16px;
}

QPushButton:hover {
    background: #3c3c3c;
    border-color: #9a9a9a;
    color: #f7f7f7;
}

QPushButton:pressed {
    background: #232323;
}

QPushButton:disabled {
    background: #282828;
    color: #7a7a7a;
    border-color: #383838;
}

QPushButton[accent="true"] {
    background: #6e6e6e;
    border-color: #6e6e6e;
    color: #ffffff;
    font-weight: 600;
}

QPushButton[accent="true"]:hover {
    background: #888888;
    border-color: #888888;
    color: #ffffff;
}

QPushButton[accent="true"]:pressed {
    background: #4a4a4a;
    border-color: #4a4a4a;
}

QPushButton[accent="true"]:disabled {
    background: #444444;
    border-color: #444444;
    color: #969696;
}

QPushButton[compact="true"] {
    padding: 2px;
    min-height: 16px;
    font-weight: 600;
}

QCheckBox {
    color: #d0d0d0;
    spacing: 6px;
}

QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid #5a5a5a;
    border-radius: 2px;
    background: #242424;
}

QCheckBox::indicator:hover {
    border-color: #a0a0a0;
}

QCheckBox::indicator:checked {
    background: #6e6e6e;
    border-color: #a0a0a0;
    image: url(:/icons/check.svg);
}

QCheckBox::indicator:disabled {
    background: #282828;
    border-color: #383838;
}

QTabWidget::pane {
    background: #1f1f1f;
    border: none;
    border-radius: 8px;
    top: -1px;
}

QTabBar {
    background: #1f1f1f;
}

QTabBar::tab {
    background: transparent;
    color: #a8a8a8;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 6px 13px;
    margin-right: 4px;
}

QTabBar::tab:selected {
    background: #303030;
    color: #f0f0f0;
    border: 1px solid #9a9a9a;
    font-weight: 600;
}

QTabBar::tab:hover {
    background: #303030;
    color: #f7f7f7;
    border: 1px solid #9a9a9a;
}

QTabBar::tab:selected:hover {
    background: #3c3c3c;
    color: #f7f7f7;
    border: 1px solid #9a9a9a;
}

QProgressBar {
    background: #242424;
    color: #dedede;
    border: 1px solid #474747;
    border-radius: 4px;
    text-align: center;
    min-height: 16px;
}

QProgressBar::chunk {
    background: #6e6e6e;
    border-radius: 3px;
    margin: 1px;
}

QPlainTextEdit {
    background: #222222;
    color: #d4d4d4;
    border: 1px solid #3c3c3c;
    border-radius: 7px;
    padding: 6px;
    selection-background-color: #555555;
}

QPlainTextEdit#logView {
    border: 1px solid #3c3c3c;
    border-radius: 6px;
    padding: 6px;
}

QSlider::groove:horizontal {
    height: 5px;
    background: #3c3c3c;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #9a9a9a;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    width: 12px;
    height: 12px;
    margin: -4px 0;
    border-radius: 4px;
    background: #f0f0f0;
    border: 2px solid #9a9a9a;
}

QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px;
}

QScrollBar::handle:vertical {
    background: #505050;
    border-radius: 3px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background: #6a6a6a;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}

QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}

QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 2px;
}

QScrollBar::handle:horizontal {
    background: #505050;
    border-radius: 3px;
    min-width: 24px;
}

QScrollBar::handle:horizontal:hover {
    background: #6a6a6a;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}

QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
}

QMenuBar {
    background: #2a2a2a;
    border-bottom: 1px solid #3c3c3c;
    padding: 2px 4px;
}

QMenu {
    background: #2a2a2a;
    border: 1px solid #3c3c3c;
    border-radius: 6px;
    padding: 6px;
}

QMenu::item {
    color: #d8d8d8;
    border-radius: 4px;
    padding: 5px 20px 5px 12px;
}

QMenu::item:selected {
    background: #3c3c3c;
    color: #ffffff;
}

QMenu::separator {
    height: 1px;
    background: #3c3c3c;
    margin: 4px 8px;
}

QStatusBar {
    background: #1a1a1a;
    color: #b0b0b0;
    border-top: 1px solid #333333;
}

QStatusBar::item {
    border: none;
}

QSplitter::handle {
    background: transparent;
}

QSplitter::handle:hover {
    background: transparent;
}

QDialog {
    background: #1f1f1f;
}

QToolTip {
    background: #121212;
    color: #f2f2f2;
    border: 1px solid #3c3c3c;
    padding: 2px 6px;
    font-size: 13px;
}
)");
    }

    QString lightStyleSheet()
    {
        return QString::fromLatin1(R"(
QMainWindow, QWidget#appRoot {
    background: #f0f0f0;
}

QWidget#tabPage, QWidget#settingsPage {
    background: transparent;
}

QScrollArea {
    background: transparent;
    border: none;
}

QScrollArea > QWidget > QWidget {
    background: transparent;
}

QFrame#panelCard, QFrame#surfaceCard {
    background: #ffffff;
    border: 1px solid #dcdcdc;
    border-radius: 7px;
}

QFrame#plotCard {
    background: #ffffff;
    border: 1px solid #dcdcdc;
    border-radius: 8px;
}

QFrame#playbackInfoBar {
    background: #f4f4f4;
    border: 1px solid #d4d4d4;
    border-radius: 5px;
}

QTabWidget#mainTabs {
    background: transparent;
    border: none;
}

QTabWidget#mainTabs::pane {
    background: #ffffff;
    border: 1px solid #dcdcdc;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#mainTabs QTabBar {
    background: transparent;
}

QTabWidget#mainTabs QTabBar::tab {
    background: #ffffff;
    color: #333333;
    border: 1px solid #cccccc;
    border-radius: 4px;
    padding: 4px 10px;
    margin-right: 6px;
    margin-bottom: 4px;
}

QTabWidget#mainTabs QTabBar::tab:selected {
    background: #ffffff;
    color: #333333;
    border: 2px solid #5c5c5c;
    padding: 3px 9px;
}

QTabWidget#mainTabs QTabBar::tab:hover {
    background: #f5f5f5;
    border-color: #a0a0a0;
    color: #1f1f1f;
}

QTabWidget#mainTabs QTabBar::tab:selected:hover {
    background: #ffffff;
    color: #333333;
    border: 2px solid #5c5c5c;
}

#deviceTabs {
    background: transparent;
    border: none;
}

#deviceTabs QTabBar {
    background: transparent;
}

#deviceTabs QTabBar::tab {
    background: #ffffff;
    color: #333333;
    border: 1px solid #cccccc;
    border-radius: 4px;
    padding: 2px 3px;
    margin-right: 2px;
    margin-bottom: 4px;
    font-size: 12px;
}

#deviceTabs QTabBar::tab:selected {
    background: #ffffff;
    color: #333333;
    border: 2px solid #5c5c5c;
    padding: 1px 2px;
}

#deviceTabs QTabBar::tab:hover {
    background: #f5f5f5;
    border-color: #a0a0a0;
    color: #1f1f1f;
}

#deviceTabs QTabBar::tab:selected:hover {
    background: #ffffff;
    color: #333333;
    border: 2px solid #5c5c5c;
}

QTabWidget#spectrumTabs {
    background: transparent;
    border: none;
}

QTabWidget#spectrumTabs::pane {
    background: #ffffff;
    border: 1px solid #dcdcdc;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#spectrumTabs QTabBar {
    background: transparent;
}

QTabWidget#spectrumTabs QTabBar::tab {
    background: #f4f4f4;
    color: #707070;
    border: 1px solid #dcdcdc;
    border-radius: 4px;
    padding: 4px 14px;
    margin-right: 6px;
    margin-bottom: 6px;
}

QTabWidget#spectrumTabs QTabBar::tab:selected {
    background: #ffffff;
    color: #1f1f1f;
    border-color: #5c5c5c;
    font-weight: 600;
}

QTabWidget#spectrumTabs QTabBar::tab:hover {
    background: #ececec;
    color: #1f1f1f;
}

QTabWidget#spectrumTabs QTabBar::tab:selected:hover {
    background: #ffffff;
}

QFrame#panelAccent {
    background: #5c5c5c;
    border: none;
    border-radius: 2px;
}

QLabel {
    color: #3a3a3a;
    background: transparent;
}

QLabel#panelTitle {
    color: #1f1f1f;
    font-size: 13px;
    font-weight: 600;
}

QLabel[role="hint"] {
    color: #7a7a7a;
    font-size: 12px;
}

QToolButton#panelHelp {
    background: #f2f2f2;
    color: #5c5c5c;
    border: 1px solid #c4c4c4;
    border-radius: 6px;
    font-size: 11px;
    font-weight: 600;
    padding: 0;
}

QToolButton#panelHelp:hover {
    background: #e8e8e8;
    border-color: #a0a0a0;
}

QToolButton#panelCollapse {
    background: transparent;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 0;
}

QToolButton#panelCollapse:hover {
    background: #ececec;
    border-color: #c0c0c0;
}

QLabel[role="status"] {
    color: #555555;
}

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: #ffffff;
    color: #1f1f1f;
    border: 1px solid #d0d0d0;
    border-radius: 4px;
    padding: 3px 6px;
    min-height: 17px;
    selection-background-color: #5c5c5c;
    selection-color: #ffffff;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #5c5c5c;
}

QSpinBox, QDoubleSpinBox {
    padding-right: 19px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    background: #f5f5f5;
    border-left: 1px solid #d0d0d0;
    border-top-right-radius: 4px;
}

QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    background: #f5f5f5;
    border-left: 1px solid #d0d0d0;
    border-top: 1px solid #e5e5e5;
    border-bottom-right-radius: 4px;
}

QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #ededed;
}

QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
    image: url(:/icons/spin_up.svg);
    width: 8px;
    height: 8px;
}

QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
    image: url(:/icons/spin_down.svg);
    width: 8px;
    height: 8px;
}

QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled {
    background: #f5f5f5;
    color: #a3a3a3;
    border-color: #e3e3e3;
}

QComboBox {
    border-radius: 4px;
    padding-right: 24px;
}

QComboBox::drop-down {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 20px;
    background: #f5f5f5;
    border: none;
    border-left: 1px solid #d0d0d0;
    border-top-right-radius: 4px;
    border-bottom-right-radius: 4px;
}

QComboBox::drop-down:hover {
    background: #ededed;
}

QComboBox::down-arrow {
    image: url(:/icons/spin_down.svg);
    width: 8px;
    height: 8px;
}

QComboBox QAbstractItemView {
    background: #ffffff;
    color: #1f1f1f;
    border: 1px solid #d0d0d0;
    border-radius: 4px;
    padding: 4px;
    selection-background-color: #ebebeb;
    selection-color: #1f1f1f;
    outline: 0;
}

QListWidget#comboPopupList {
    background: transparent;
    color: #1f1f1f;
    border: none;
    outline: 0;
    padding: 2px;
}

QListWidget#comboPopupList::item {
    padding: 5px 10px;
    border-radius: 4px;
}

QListWidget#comboPopupList::item:selected {
    background: #ebebeb;
    color: #1f1f1f;
}

QFrame#comboSubmenuPanel {
    background: transparent;
    border: none;
    border-left: 1px solid #e5e5e5;
}

QPushButton[channelOption="true"] {
    background: transparent;
    color: #3a3a3a;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 2px 4px;
    min-width: 24px;
    min-height: 16px;
}

QPushButton[channelOption="true"]:hover {
    background: #f5f5f5;
    border-color: #cccccc;
    color: #1f1f1f;
}

QPushButton[channelOption="true"]:pressed {
    background: #e5e5e5;
}

QPushButton[channelOption="true"]:checked {
    background: #5c5c5c;
    border-color: #6a6a6a;
    color: #ffffff;
    font-weight: 600;
}

QPushButton {
    background: #ffffff;
    color: #333333;
    border: 1px solid #cccccc;
    border-radius: 4px;
    padding: 4px 10px;
    min-height: 16px;
}

QPushButton:hover {
    background: #f5f5f5;
    border-color: #a0a0a0;
    color: #1f1f1f;
}

QPushButton:pressed {
    background: #e5e5e5;
}

QPushButton:disabled {
    background: #f6f6f6;
    color: #ababab;
    border-color: #e3e3e3;
}

QPushButton[accent="true"] {
    background: #5c5c5c;
    border-color: #5c5c5c;
    color: #ffffff;
    font-weight: 600;
}

QPushButton[accent="true"]:hover {
    background: #6a6a6a;
    border-color: #6a6a6a;
    color: #ffffff;
}

QPushButton[accent="true"]:pressed {
    background: #444444;
    border-color: #444444;
}

QPushButton[accent="true"]:disabled {
    background: #c4c4c4;
    border-color: #c4c4c4;
    color: #f7f7f7;
}

QPushButton[compact="true"] {
    padding: 2px;
    min-height: 16px;
    font-weight: 600;
}

QCheckBox {
    color: #3d3d3d;
    spacing: 6px;
}

QTabWidget::pane {
    background: #f4f4f4;
    border: none;
    border-radius: 8px;
    top: -1px;
}

QTabBar {
    background: #f4f4f4;
}

QTabBar::tab {
    background: transparent;
    color: #707070;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 6px 13px;
    margin-right: 4px;
}

QTabBar::tab:selected {
    background: #ffffff;
    color: #1f1f1f;
    border: 1px solid #5c5c5c;
    font-weight: 600;
}

QTabBar::tab:hover {
    background: #f5f5f5;
    color: #1f1f1f;
    border: 1px solid #a0a0a0;
}

QTabBar::tab:selected:hover {
    background: #f5f5f5;
    color: #1f1f1f;
    border: 1px solid #a0a0a0;
}

QProgressBar {
    background: #ffffff;
    color: #333333;
    border: 1px solid #cccccc;
    border-radius: 4px;
    text-align: center;
    min-height: 16px;
}

QProgressBar::chunk {
    background: #5c5c5c;
    border-radius: 3px;
    margin: 1px;
}

QPlainTextEdit {
    background: #ffffff;
    color: #2b2b2b;
    border: 1px solid #dcdcdc;
    border-radius: 7px;
    padding: 6px;
    selection-background-color: #d9d9d9;
}

QPlainTextEdit#logView {
    border: 1px solid #dcdcdc;
    border-radius: 6px;
    padding: 6px;
}

QSlider::groove:horizontal {
    height: 5px;
    background: #dedede;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #5c5c5c;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    width: 12px;
    height: 12px;
    margin: -4px 0;
    border-radius: 4px;
    background: #ffffff;
    border: 2px solid #5c5c5c;
}

QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px;
}

QScrollBar::handle:vertical {
    background: #c8c8c8;
    border-radius: 3px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background: #a8a8a8;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}

QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}

QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 2px;
}

QScrollBar::handle:horizontal {
    background: #c8c8c8;
    border-radius: 3px;
    min-width: 24px;
}

QScrollBar::handle:horizontal:hover {
    background: #a8a8a8;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}

QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
}

QMenuBar {
    background: #ffffff;
    border-bottom: 1px solid #dcdcdc;
    padding: 2px 4px;
}

QMenu {
    background: #ffffff;
    border: 1px solid #dcdcdc;
    border-radius: 6px;
    padding: 6px;
}

QMenu::item {
    color: #3a3a3a;
    border-radius: 4px;
    padding: 5px 20px 5px 12px;
}

QMenu::item:selected {
    background: #ededed;
    color: #1f1f1f;
}

QMenu::separator {
    height: 1px;
    background: #e5e5e5;
    margin: 4px 8px;
}

QStatusBar {
    background: #f2f2f2;
    color: #555555;
    border-top: 1px solid #dcdcdc;
}

QStatusBar::item {
    border: none;
}

QSplitter::handle {
    background: transparent;
}

QSplitter::handle:hover {
    background: transparent;
}

QDialog {
    background: #f2f2f2;
}

QToolTip {
    background: #1f1f1f;
    color: #fafafa;
    border: 1px solid #3a3a3a;
    padding: 2px 6px;
    font-size: 13px;
}
)");
    }
}

QString beamedge::client::appStyleSheet(bool dark)
{
    gDarkTheme = dark;
    return dark ? darkStyleSheet() : lightStyleSheet();
}

bool beamedge::client::darkTheme()
{
    return gDarkTheme;
}

void beamedge::client::applyUiFont()
{
    QFont app_font;
    if (I18n::english())
    {
        // GitHub-style system sans stack for Latin text, with CJK fallbacks.
        app_font.setFamilies({QStringLiteral("Segoe UI Variable Text"),
                              QStringLiteral("Segoe UI"),
                              QStringLiteral("Noto Sans"),
                              QStringLiteral("Helvetica Neue"),
                              QStringLiteral("Arial"),
                              QStringLiteral("Microsoft YaHei UI"),
                              QStringLiteral("Microsoft YaHei"),
                              QStringLiteral("Noto Sans SC")});
        app_font.setPixelSize(14);
        app_font.setHintingPreference(QFont::PreferNoHinting);
    }
    else
    {
        app_font.setFamilies({QStringLiteral("Microsoft YaHei UI"),
                              QStringLiteral("Microsoft YaHei"),
                              QStringLiteral("Noto Sans CJK SC"),
                              QStringLiteral("Noto Sans SC"),
                              QStringLiteral("Noto Sans"),
                              QStringLiteral("Segoe UI")});
        app_font.setPointSize(10);
        app_font.setHintingPreference(QFont::PreferFullHinting);
    }
    app_font.setStyleHint(QFont::SansSerif);
    app_font.setStyleStrategy(QFont::PreferAntialias);
    QApplication::setFont(app_font);
}
