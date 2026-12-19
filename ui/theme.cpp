#include "ui/theme.h"

namespace
{
    bool gDarkTheme = true;

    QString darkStyleSheet()
    {
        return QString::fromLatin1(R"(
QMainWindow, QWidget#appRoot {
    background: #1b232c;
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
    background: #252f3a;
    border: 1px solid #37434f;
    border-radius: 7px;
}

QFrame#plotCard {
    background: #202932;
    border: 1px solid #34404c;
    border-radius: 8px;
}

QTabWidget#mainTabs {
    background: transparent;
    border: none;
}

QTabWidget#mainTabs::pane {
    background: #202932;
    border: 1px solid #34404c;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#mainTabs QTabBar {
    background: transparent;
}

QTabWidget#mainTabs QTabBar::tab {
    background: #2a3540;
    color: #d3dde6;
    border: 1px solid #3f4c59;
    border-radius: 4px;
    padding: 4px 10px;
    margin-right: 6px;
    margin-bottom: 4px;
}

QTabWidget#mainTabs QTabBar::tab:selected {
    background: #2a3540;
    color: #d3dde6;
    border: 2px solid #5b7fa2;
    padding: 3px 9px;
}

QTabWidget#mainTabs QTabBar::tab:hover {
    background: #34414d;
    border-color: #6c8aa6;
    color: #e8f0f7;
}

QTabWidget#mainTabs QTabBar::tab:selected:hover {
    background: #2a3540;
    color: #d3dde6;
    border: 2px solid #5b7fa2;
}

QTabWidget#spectrumTabs {
    background: transparent;
    border: none;
}

QTabWidget#spectrumTabs::pane {
    background: #202932;
    border: 1px solid #34404c;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#spectrumTabs QTabBar {
    background: transparent;
}

QTabWidget#spectrumTabs QTabBar::tab {
    background: #1b232c;
    color: #9fadbb;
    border: 1px solid #34404c;
    border-radius: 4px;
    padding: 4px 14px;
    margin-right: 6px;
    margin-bottom: 6px;
}

QTabWidget#spectrumTabs QTabBar::tab:selected {
    background: #2b3b4c;
    color: #d7e6f3;
    border-color: #4e6d8a;
    font-weight: 600;
}

QTabWidget#spectrumTabs QTabBar::tab:hover {
    background: #25303b;
    color: #d7e6f3;
}

QTabWidget#spectrumTabs QTabBar::tab:selected:hover {
    background: #2b3b4c;
}

QFrame#panelAccent {
    background: #5b7fa2;
    border: none;
    border-radius: 2px;
}

QLabel {
    color: #c9d5df;
    background: transparent;
}

QLabel#panelTitle {
    color: #e2eaf2;
    font-size: 13px;
    font-weight: 600;
}

QLabel[role="hint"] {
    color: #8e9dac;
    font-size: 12px;
}

QToolButton#panelHelp {
    background: #2b3540;
    color: #93b4d4;
    border: 1px solid #40505f;
    border-radius: 6px;
    font-size: 11px;
    font-weight: 600;
    padding: 0;
}

QToolButton#panelHelp:hover {
    background: #34414d;
    border-color: #5b7895;
}

QLabel[role="status"] {
    color: #aab7c3;
}

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: #202932;
    color: #d6e0e9;
    border: 1px solid #3b4855;
    border-radius: 4px;
    padding: 3px 6px;
    min-height: 17px;
    selection-background-color: #577b9e;
    selection-color: #ffffff;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #6d91b3;
}

QSpinBox, QDoubleSpinBox {
    padding-right: 19px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    background: #2a3540;
    border-left: 1px solid #3b4855;
    border-top-right-radius: 4px;
}

QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    background: #2a3540;
    border-left: 1px solid #3b4855;
    border-top: 1px solid #34404c;
    border-bottom-right-radius: 4px;
}

QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #34414d;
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
    background: #252e37;
    color: #73808d;
    border-color: #303b46;
}

QComboBox {
    border-radius: 4px;
    padding-right: 24px;
}

QComboBox::drop-down {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 20px;
    background: #2a3540;
    border: none;
    border-left: 1px solid #3b4855;
    border-top-right-radius: 4px;
    border-bottom-right-radius: 4px;
}

QComboBox::drop-down:hover {
    background: #34414d;
}

QComboBox::down-arrow {
    image: url(:/icons/spin_down_dark.svg);
    width: 8px;
    height: 8px;
}

QComboBox QAbstractItemView {
    background: #252f3a;
    color: #d6e0e9;
    border: 1px solid #3b4855;
    border-radius: 4px;
    padding: 4px;
    selection-background-color: #34414d;
    selection-color: #e5eef6;
    outline: 0;
}

QListWidget#comboPopupList {
    background: transparent;
    color: #d6e0e9;
    border: none;
    outline: 0;
    padding: 2px;
}

QListWidget#comboPopupList::item {
    padding: 5px 10px;
    border-radius: 4px;
}

QListWidget#comboPopupList::item:selected {
    background: #34414d;
    color: #e5eef6;
}

QFrame#comboSubmenuPanel {
    background: transparent;
    border: none;
    border-left: 1px solid #34414e;
}

QPushButton[channelOption="true"] {
    background: transparent;
    color: #d6e0e9;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 2px 4px;
    min-width: 24px;
    min-height: 16px;
}

QPushButton[channelOption="true"]:hover {
    background: #34414d;
    border-color: #4f6275;
    color: #e8f0f7;
}

QPushButton[channelOption="true"]:pressed {
    background: #26323d;
}

QPushButton[channelOption="true"]:checked {
    background: #577b9e;
    border-color: #6b91b3;
    color: #ffffff;
    font-weight: 600;
}

QPushButton {
    background: #2a3540;
    color: #d3dde6;
    border: 1px solid #3f4c59;
    border-radius: 4px;
    padding: 4px 10px;
    min-height: 16px;
}

QPushButton:hover {
    background: #34414d;
    border-color: #6c8aa6;
    color: #e8f0f7;
}

QPushButton:pressed {
    background: #26323d;
}

QPushButton:disabled {
    background: #252e37;
    color: #6f7c89;
    border-color: #303b46;
}

QPushButton[accent="true"] {
    background: #577b9e;
    border-color: #577b9e;
    color: #ffffff;
    font-weight: 600;
}

QPushButton[accent="true"]:hover {
    background: #6b91b3;
    border-color: #6b91b3;
    color: #ffffff;
}

QPushButton[accent="true"]:pressed {
    background: #46657f;
    border-color: #46657f;
}

QPushButton[accent="true"]:disabled {
    background: #3b4b59;
    border-color: #3b4b59;
    color: #8b99a7;
}

QPushButton[compact="true"] {
    padding: 2px;
    min-height: 16px;
    font-weight: 600;
}

QCheckBox {
    color: #c2cdd8;
    spacing: 6px;
}

QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid #4a5a6a;
    border-radius: 2px;
    background: #202932;
}

QCheckBox::indicator:hover {
    border-color: #6d91b3;
}

QCheckBox::indicator:checked {
    background: #577b9e;
    border-color: #6d91b3;
    image: url(:/icons/check.svg);
}

QCheckBox::indicator:disabled {
    background: #252e37;
    border-color: #303b46;
}

QTabWidget::pane {
    background: #1b232c;
    border: none;
    border-radius: 8px;
    top: -1px;
}

QTabBar {
    background: #1b232c;
}

QTabBar::tab {
    background: transparent;
    color: #9fadbb;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 6px 13px;
    margin-right: 4px;
}

QTabBar::tab:selected {
    background: #2a3540;
    color: #d7e6f3;
    border: 1px solid #5b7fa2;
    font-weight: 600;
}

QTabBar::tab:hover {
    background: #2a3540;
    color: #e8f0f7;
    border: 1px solid #6c8aa6;
}

QTabBar::tab:selected:hover {
    background: #34414d;
    color: #e8f0f7;
    border: 1px solid #6c8aa6;
}

QProgressBar {
    background: #202932;
    color: #d3dde6;
    border: 1px solid #3f4c59;
    border-radius: 4px;
    text-align: center;
    min-height: 16px;
}

QProgressBar::chunk {
    background: #577b9e;
    border-radius: 3px;
    margin: 1px;
}

QPlainTextEdit {
    background: #1e2630;
    color: #c8d3dd;
    border: 1px solid #34414e;
    border-radius: 7px;
    padding: 6px;
    selection-background-color: #3d5873;
}

QPlainTextEdit#logView {
    border: 1px solid #34414e;
    border-radius: 6px;
    padding: 6px;
}

QSlider::groove:horizontal {
    height: 5px;
    background: #34414e;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #5d7f9f;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    width: 12px;
    height: 12px;
    margin: -4px 0;
    border-radius: 4px;
    background: #d8e2ea;
    border: 2px solid #5d7f9f;
}

QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px;
}

QScrollBar::handle:vertical {
    background: #465565;
    border-radius: 3px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background: #5c7083;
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
    background: #465565;
    border-radius: 3px;
    min-width: 24px;
}

QScrollBar::handle:horizontal:hover {
    background: #5c7083;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}

QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
}

QMenuBar {
    background: #252f3a;
    border-bottom: 1px solid #34414e;
    padding: 2px 4px;
}

QMenu {
    background: #252f3a;
    border: 1px solid #34414e;
    border-radius: 6px;
    padding: 6px;
}

QMenu::item {
    color: #c9d5df;
    border-radius: 4px;
    padding: 5px 20px 5px 12px;
}

QMenu::item:selected {
    background: #34414d;
    color: #e0edf8;
}

QMenu::separator {
    height: 1px;
    background: #34414e;
    margin: 4px 8px;
}

QStatusBar {
    background: #19212a;
    color: #a9b6c3;
    border-top: 1px solid #2e3944;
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
    background: #1b232c;
}

QToolTip {
    background: #10161d;
    color: #e5edf5;
    border: 1px solid #34414e;
    padding: 2px 6px;
    font-size: 13px;
}
)");
    }

    QString lightStyleSheet()
    {
        return QString::fromLatin1(R"(
QMainWindow, QWidget#appRoot {
    background: #e8edf4;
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
    border: 1px solid #d8e1ec;
    border-radius: 7px;
}

QFrame#plotCard {
    background: #ffffff;
    border: 1px solid #d8e1ec;
    border-radius: 8px;
}

QTabWidget#mainTabs {
    background: transparent;
    border: none;
}

QTabWidget#mainTabs::pane {
    background: #ffffff;
    border: 1px solid #d8e1ec;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#mainTabs QTabBar {
    background: transparent;
}

QTabWidget#mainTabs QTabBar::tab {
    background: #ffffff;
    color: #2b3a4d;
    border: 1px solid #c9d5e3;
    border-radius: 4px;
    padding: 4px 10px;
    margin-right: 6px;
    margin-bottom: 4px;
}

QTabWidget#mainTabs QTabBar::tab:selected {
    background: #ffffff;
    color: #2b3a4d;
    border: 2px solid #3f6fa8;
    padding: 3px 9px;
}

QTabWidget#mainTabs QTabBar::tab:hover {
    background: #f3f6fa;
    border-color: #8ba7c5;
    color: #2f5f95;
}

QTabWidget#mainTabs QTabBar::tab:selected:hover {
    background: #ffffff;
    color: #2b3a4d;
    border: 2px solid #3f6fa8;
}

QTabWidget#spectrumTabs {
    background: transparent;
    border: none;
}

QTabWidget#spectrumTabs::pane {
    background: #ffffff;
    border: 1px solid #d8e1ec;
    border-radius: 8px;
    top: -1px;
}

QTabWidget#spectrumTabs QTabBar {
    background: transparent;
}

QTabWidget#spectrumTabs QTabBar::tab {
    background: #eef2f8;
    color: #5a6a80;
    border: 1px solid #d8e1ec;
    border-radius: 4px;
    padding: 4px 14px;
    margin-right: 6px;
    margin-bottom: 6px;
}

QTabWidget#spectrumTabs QTabBar::tab:selected {
    background: #ffffff;
    color: #2f5f95;
    border-color: #3f6fa8;
    font-weight: 600;
}

QTabWidget#spectrumTabs QTabBar::tab:hover {
    background: #e7edf4;
    color: #2f5f95;
}

QTabWidget#spectrumTabs QTabBar::tab:selected:hover {
    background: #ffffff;
}

QFrame#panelAccent {
    background: #3f6fa8;
    border: none;
    border-radius: 2px;
}

QLabel {
    color: #334155;
    background: transparent;
}

QLabel#panelTitle {
    color: #1e293b;
    font-size: 13px;
    font-weight: 600;
}

QLabel[role="hint"] {
    color: #6b7a8f;
    font-size: 12px;
}

QToolButton#panelHelp {
    background: #eff3f8;
    color: #3f6fa8;
    border: 1px solid #b7c6d8;
    border-radius: 6px;
    font-size: 11px;
    font-weight: 600;
    padding: 0;
}

QToolButton#panelHelp:hover {
    background: #dfe7f0;
    border-color: #8ba7c5;
}

QLabel[role="status"] {
    color: #475569;
}

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: #ffffff;
    color: #1e293b;
    border: 1px solid #ccd7e5;
    border-radius: 4px;
    padding: 3px 6px;
    min-height: 17px;
    selection-background-color: #3f6fa8;
    selection-color: #ffffff;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #3f6fa8;
}

QSpinBox, QDoubleSpinBox {
    padding-right: 19px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    background: #f4f7fb;
    border-left: 1px solid #ccd7e5;
    border-top-right-radius: 4px;
}

QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    background: #f4f7fb;
    border-left: 1px solid #ccd7e5;
    border-top: 1px solid #e2e8f0;
    border-bottom-right-radius: 4px;
}

QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #e9eff6;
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
    background: #f4f7fb;
    color: #9aa8b8;
    border-color: #e1e7ef;
}

QComboBox {
    border-radius: 4px;
    padding-right: 24px;
}

QComboBox::drop-down {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 20px;
    background: #f4f7fb;
    border: none;
    border-left: 1px solid #ccd7e5;
    border-top-right-radius: 4px;
    border-bottom-right-radius: 4px;
}

QComboBox::drop-down:hover {
    background: #e9eff6;
}

QComboBox::down-arrow {
    image: url(:/icons/spin_down.svg);
    width: 8px;
    height: 8px;
}

QComboBox QAbstractItemView {
    background: #ffffff;
    color: #1e293b;
    border: 1px solid #ccd7e5;
    border-radius: 4px;
    padding: 4px;
    selection-background-color: #e6edf5;
    selection-color: #1e293b;
    outline: 0;
}

QListWidget#comboPopupList {
    background: transparent;
    color: #1e293b;
    border: none;
    outline: 0;
    padding: 2px;
}

QListWidget#comboPopupList::item {
    padding: 5px 10px;
    border-radius: 4px;
}

QListWidget#comboPopupList::item:selected {
    background: #e6edf5;
    color: #1e293b;
}

QFrame#comboSubmenuPanel {
    background: transparent;
    border: none;
    border-left: 1px solid #e2e8f0;
}

QPushButton[channelOption="true"] {
    background: transparent;
    color: #334155;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 2px 4px;
    min-width: 24px;
    min-height: 16px;
}

QPushButton[channelOption="true"]:hover {
    background: #f3f6fa;
    border-color: #c9d5e3;
    color: #2f5f95;
}

QPushButton[channelOption="true"]:pressed {
    background: #e2e8f0;
}

QPushButton[channelOption="true"]:checked {
    background: #3f6fa8;
    border-color: #35608f;
    color: #ffffff;
    font-weight: 600;
}

QPushButton {
    background: #ffffff;
    color: #2b3a4d;
    border: 1px solid #c9d5e3;
    border-radius: 4px;
    padding: 4px 10px;
    min-height: 16px;
}

QPushButton:hover {
    background: #f3f6fa;
    border-color: #8ba7c5;
    color: #2f5f95;
}

QPushButton:pressed {
    background: #e5eefb;
}

QPushButton:disabled {
    background: #f5f7fa;
    color: #a3afbd;
    border-color: #e1e7ef;
}

QPushButton[accent="true"] {
    background: #3f6fa8;
    border-color: #3f6fa8;
    color: #ffffff;
    font-weight: 600;
}

QPushButton[accent="true"]:hover {
    background: #35608f;
    border-color: #35608f;
    color: #ffffff;
}

QPushButton[accent="true"]:pressed {
    background: #2b527a;
    border-color: #2b527a;
}

QPushButton[accent="true"]:disabled {
    background: #b7c6d8;
    border-color: #b7c6d8;
    color: #f2f6fc;
}

QPushButton[compact="true"] {
    padding: 2px;
    min-height: 16px;
    font-weight: 600;
}

QCheckBox {
    color: #37475c;
    spacing: 6px;
}

QTabWidget::pane {
    background: #eef2f8;
    border: none;
    border-radius: 8px;
    top: -1px;
}

QTabBar {
    background: #eef2f8;
}

QTabBar::tab {
    background: transparent;
    color: #5a6a80;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 6px 13px;
    margin-right: 4px;
}

QTabBar::tab:selected {
    background: #ffffff;
    color: #2f5f95;
    border: 1px solid #3f6fa8;
    font-weight: 600;
}

QTabBar::tab:hover {
    background: #f3f6fa;
    color: #2f5f95;
    border: 1px solid #8ba7c5;
}

QTabBar::tab:selected:hover {
    background: #f3f6fa;
    color: #2f5f95;
    border: 1px solid #8ba7c5;
}

QProgressBar {
    background: #ffffff;
    color: #2b3a4d;
    border: 1px solid #c9d5e3;
    border-radius: 4px;
    text-align: center;
    min-height: 16px;
}

QProgressBar::chunk {
    background: #3f6fa8;
    border-radius: 3px;
    margin: 1px;
}

QPlainTextEdit {
    background: #ffffff;
    color: #263445;
    border: 1px solid #d8e1ec;
    border-radius: 7px;
    padding: 6px;
    selection-background-color: #cfe0f7;
}

QPlainTextEdit#logView {
    border: 1px solid #d8e1ec;
    border-radius: 6px;
    padding: 6px;
}

QSlider::groove:horizontal {
    height: 5px;
    background: #dbe4ef;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #3f6fa8;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    width: 12px;
    height: 12px;
    margin: -4px 0;
    border-radius: 4px;
    background: #ffffff;
    border: 2px solid #3f6fa8;
}

QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px;
}

QScrollBar::handle:vertical {
    background: #c2cfdf;
    border-radius: 3px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background: #9db2ca;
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
    background: #c2cfdf;
    border-radius: 3px;
    min-width: 24px;
}

QScrollBar::handle:horizontal:hover {
    background: #9db2ca;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}

QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
}

QMenuBar {
    background: #ffffff;
    border-bottom: 1px solid #d8e1ec;
    padding: 2px 4px;
}

QMenu {
    background: #ffffff;
    border: 1px solid #d8e1ec;
    border-radius: 6px;
    padding: 6px;
}

QMenu::item {
    color: #334155;
    border-radius: 4px;
    padding: 5px 20px 5px 12px;
}

QMenu::item:selected {
    background: #e9eff6;
    color: #2f5f95;
}

QMenu::separator {
    height: 1px;
    background: #e2e8f0;
    margin: 4px 8px;
}

QStatusBar {
    background: #eef2f7;
    color: #475569;
    border-top: 1px solid #d8e1ec;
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
    background: #eef2f7;
}

QToolTip {
    background: #1e293b;
    color: #f8fafc;
    border: 1px solid #334155;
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
