// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sarah Rose
#pragma once

#include "lockstep_clock.hpp"
#include "rf_channel.hpp"

#include <QMainWindow>
#include <QString>
#include <memory>

class RadioWidget;
class EmulatorThread;
class SystemLocation;
class QCheckBox;
class QAction;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QTimer;
class QToolBar;

// Two independent radios with a shared virtual RF medium.
class DualRadioWindow : public QMainWindow {
public:
	explicit DualRadioWindow(QWidget *parent = nullptr);
	~DualRadioWindow() override;

	void setCodecBackup(const QString &path);
	void setAutoRestore(bool on) { auto_restore_ = on; }
	void restoreLastSession();
	void loadRadio(int side, const QString &firmware, const QString &dataBackup = QString(), uint32_t dmrId = 0);
	void loadRadioFromPath(int side, const QString &firmware);
	void hotloadRadio(int side, const QString &firmware);
	void hotloadAll(const QString &firmware);
	// Bridge a radio's UART0 to a localhost TCP port (0 = any free port) instead of a PTY.
	// Takes effect on the next load or reset of that radio.
	void setUartTcpPort(int side, int port);
	void setMicTone(bool on);
	void setIdleSkip(bool on);
	void setLockstep(bool on);

protected:
	void closeEvent(QCloseEvent *event) override;

private:
	struct Pane {
		QGroupBox *box = nullptr;
		RadioWidget *radio = nullptr;
		EmulatorThread *emu = nullptr;
		QLabel *title = nullptr;
		QLabel *status = nullptr;
		QLabel *pc = nullptr;
		QLabel *uart = nullptr;
		QLineEdit *dmrId = nullptr;
		QAction *pauseAction = nullptr;
		QString firmwarePath;
		QString dataPath;
	};

	void buildUi();
	void buildPane(int side);
	void openFirmware(int side);
	void openData(int side);
	void reload(int side);
	void reloadAll();
	void chooseCodec();
	void updateLinkStats();
	void setCodecLabel();
	void loadSettings();
	void saveSettings();

	std::shared_ptr<VirtualRfIqChannel> iq_;
	std::shared_ptr<LockstepClock> lockstep_ = std::make_shared<LockstepClock>();
	Pane panes_[2];
	QString codecBackup_;
	SystemLocation *location_ = nullptr;
	QToolBar *toolbar_ = nullptr;
	QCheckBox *linkToggle_ = nullptr;
	QCheckBox *micToneToggle_ = nullptr;
	QCheckBox *lockstepToggle_ = nullptr;
	QComboBox *tsCombo_ = nullptr;
	QLabel *linkStats_ = nullptr;
	QLabel *codecLabel_ = nullptr;
	QTimer *statsTimer_ = nullptr;
	bool auto_restore_ = true;
};
