/*
 * Create advanced cross-platform GUI dialogs from the command line.
 * Run `guid --help` for details.
 *
 * Copyright (C) 2021-2025  Jean-Philippe Fleury <https://github.com/jpfleury>
 * Copyright (C) 2014  Thomas Lübking <thomas.luebking@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "Guid.h"
#include "GuidHelpData.hpp"
#include "qrcodegen/qrcodegen.hpp"

#include <QAbstractItemView>
#include <QAction>
#include <QBoxLayout>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDate>
#include <QDesktopWidget>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QFontDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImageReader>
#include <QInputDialog>
#include <QLineEdit>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaEnum>
#include <QMovie>
#include <QProcess>
#include <QProgressDialog>
#include <QPropertyAnimation>
#include <QProxyStyle>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QSocketNotifier>
#include <QSpinBox>
#include <QStringBuilder>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextCodec>
#include <QThread>
#include <QTimer>
#include <QTimerEvent>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtMath>

#include <algorithm>

#if QT_VERSION >= 0x050000
// this is to hack access to the --title parameter in Qt5
#include <QWindow>
#endif

#include <QtDebug>

#include <cfloat>

#ifdef Q_OS_UNIX
#include <cerrno>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#endif

/******************************************************************************
 * define
 ******************************************************************************/

/*******************
 * Qt
 *******************/

#if (QT_VERSION >= QT_VERSION_CHECK(5, 14, 0))
#define SKIP_EMPTY Qt::SkipEmptyParts
#else
#define SKIP_EMPTY QString::SkipEmptyParts
#endif

/*******************
 * Output
 *******************/

#define QOUT                  \
	QTextStream qOut(stdout); \
	qOut.setCodec("UTF-8");

#define QOUT_ERR                 \
	QTextStream qOutErr(stderr); \
	qOutErr.setCodec("UTF-8");

/*******************
 * Dialogs
 *******************/

#define IF_IS(_TYPE_) \
	if (const _TYPE_* t = qobject_cast<const _TYPE_*>(w))

#define NEXT_ARG \
	QString((++i < args.count()) ? args.at(i) : QString())

#define WARN_UNKNOWN_ARG(_KNOWN_)                             \
	if (args.at(i).startsWith("--") && args.at(i) != _KNOWN_) \
		qDebug().noquote() << m_prefixErr + "unspecific argument" << args.at(i);

#define NEW_DIALOG                                                           \
	QDialog* dlg = new QDialog;                                              \
	QVBoxLayout* tll = new QVBoxLayout(dlg);                                 \
	if (m_padding >= 0)                                                      \
		tll->setContentsMargins(m_padding, m_padding, m_padding, m_padding); \
	if (m_spacing >= 0)                                                      \
		tll->setSpacing(m_spacing);

#define SHOW_DIALOG                                                 \
	m_dialog = dlg;                                                 \
	connect(dlg, SIGNAL(finished(int)), SLOT(dialogFinished(int))); \
	if (!m_size.isNull()) {                                         \
		dlg->adjustSize();                                          \
		QSize sz = dlg->size();                                     \
		if (m_size.width() > 0)                                     \
			sz.setWidth(m_size.width());                            \
		if (m_size.height() > 0)                                    \
			sz.setHeight(m_size.height());                          \
		dlg->resize(sz);                                            \
	}                                                               \
	if (m_alwaysOnTop || m_noTaskbar) {                             \
		Qt::WindowFlags allDialogFlags = dlg->windowFlags();        \
		if (m_alwaysOnTop)                                          \
			allDialogFlags |= Qt::WindowStaysOnTopHint;             \
		if (m_noTaskbar)                                            \
			allDialogFlags |= Qt::Tool;                             \
		dlg->setWindowFlags(allDialogFlags);                        \
	}                                                               \
	dlg->show();                                                    \
	if (m_noTaskbar)                                                \
		dlg->activateWindow();                                      \
	if (m_noFocus)                                                  \
		dlg->setFocus();                                            \
	if (!m_notifyFile.isEmpty())                                    \
		notifyWhenReady();

#define FINISH_DIALOG(_BTNS_)                                                    \
	QDialogButtonBox* btns = new QDialogButtonBox(_BTNS_, Qt::Horizontal, dlg);  \
	tll->addWidget(btns);                                                        \
	btns->setStyleSheet("QPushButton {padding: 8px 12px;}");                     \
	if (!m_okCommand.isEmpty() || m_okKeepOpen)                                  \
		connect(btns, SIGNAL(accepted()), this, SLOT(printFormsAfterOKClick())); \
	else                                                                         \
		connect(btns, SIGNAL(accepted()), dlg, SLOT(accept()));                  \
	connect(btns, SIGNAL(rejected()), this, SLOT(afterCloseButtonClick()));

// We can't just set the selected tab name as bold because the tab width won't adjust,
// hence the workaround to set bold by default. This bug was solved in Qt 6.2.2:
// https://bugreports.qt.io/browse/QTBUG-6905
#define QTABBAR_STYLE \
	"QTabBar {font-weight: bold;} QTabBar::tab:!selected {font-weight: normal;}"

#define QTREEWIDGET_STYLE \
	"QHeaderView::section {border: 1px solid #E0E0E0; background: #F7F7F7; padding-left: 3px; font-weight: bold;}"

/*******************
 * Forms
 *******************/

#define SET_WIDGET_SETTINGS(ARG)                                      \
	ws = WidgetSettings();                                            \
	next_arg_split = next_arg.split('@');                             \
	foreach (QString setting, next_arg_split) {                       \
		if (setting.startsWith("addLabel="))                          \
			ws.addLabel = getWidgetSettingQString(setting);           \
		else if (setting.startsWith("addNewRowButton="))              \
			ws.addNewRowButton = getWidgetSettingBool(setting);       \
		else if (setting.startsWith("backgroundColor="))              \
			ws.backgroundColor = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("buttonText="))                   \
			ws.buttonText = getWidgetSettingQString(setting);         \
		else if (setting.startsWith("command="))                      \
			ws.command = getWidgetSettingQString(setting);            \
		else if (setting.startsWith("commandToFooter="))              \
			ws.commandToFooter = getWidgetSettingBool(setting);       \
		else if (setting.startsWith("copyColumn="))                   \
			ws.copyColumn = getWidgetSettingInt(setting);             \
		else if (setting.startsWith("defaultIndex="))                 \
			ws.defaultIndex = getWidgetSettingInt(setting);           \
		else if (setting.startsWith("defMarkerVal1="))                \
			ws.defMarkerVal1 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal2="))                \
			ws.defMarkerVal2 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal3="))                \
			ws.defMarkerVal3 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal4="))                \
			ws.defMarkerVal4 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal5="))                \
			ws.defMarkerVal5 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal6="))                \
			ws.defMarkerVal6 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal7="))                \
			ws.defMarkerVal7 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal8="))                \
			ws.defMarkerVal8 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("defMarkerVal9="))                \
			ws.defMarkerVal9 = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("disableButtons="))               \
			ws.disableButtons = getWidgetSettingBool(setting);        \
		else if (setting.startsWith("disableOkButton="))              \
			ws.disableButtons = getWidgetSettingBool(setting);        \
		else if (setting.startsWith("errCorrLevel="))                 \
			ws.errCorrLevel = getWidgetSettingQString(setting);       \
		else if (setting.startsWith("excludeFromOutput="))            \
			ws.excludeFromOutput = getWidgetSettingBool(setting);     \
		else if (setting.startsWith("foregroundColor="))              \
			ws.foregroundColor = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("hideLabel="))                    \
			ws.hideLabel = getWidgetSettingBool(setting);             \
		else if (setting.startsWith("image="))                        \
			ws.image = getWidgetSettingQString(setting);              \
		else if (setting.startsWith("imageChecked="))                 \
			ws.imageChecked = getWidgetSettingQString(setting);       \
		else if (setting.startsWith("imageHeight="))                  \
			ws.imageHeight = getWidgetSettingInt(setting);            \
		else if (setting.startsWith("imageUnchecked="))               \
			ws.imageUnchecked = getWidgetSettingQString(setting);     \
		else if (setting.startsWith("imageWidth="))                   \
			ws.imageWidth = getWidgetSettingInt(setting);             \
		else if (setting.startsWith("keepOpen="))                     \
			ws.keepOpen = getWidgetSettingBool(setting);              \
		else if (setting.startsWith("mark="))                         \
			ws.mark = getWidgetSettingBool(setting);                  \
		else if (setting.startsWith("monitor="))                      \
			ws.monitorFile = getWidgetSettingBool(setting);           \
		else if (setting.startsWith("monitorCol="))                   \
			ws.monitorCol = getWidgetSettingInt(setting);             \
		else if (setting.startsWith("monitorColSep="))                \
			ws.monitorColSep = getWidgetSettingQString(setting);      \
		else if (setting.startsWith("monitorFilePath="))              \
			ws.monitorFilePath = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorLine="))                  \
			ws.monitorLine = getWidgetSettingInt(setting);            \
		else if (setting.startsWith("monitorMarkerFile1="))           \
			ws.monitorMarkerFile1 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile2="))           \
			ws.monitorMarkerFile2 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile3="))           \
			ws.monitorMarkerFile3 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile4="))           \
			ws.monitorMarkerFile4 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile5="))           \
			ws.monitorMarkerFile5 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile6="))           \
			ws.monitorMarkerFile6 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile7="))           \
			ws.monitorMarkerFile7 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile8="))           \
			ws.monitorMarkerFile8 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorMarkerFile9="))           \
			ws.monitorMarkerFile9 = getWidgetSettingQString(setting); \
		else if (setting.startsWith("monitorVarName1="))              \
			ws.monitorVarName1 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName2="))              \
			ws.monitorVarName2 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName3="))              \
			ws.monitorVarName3 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName4="))              \
			ws.monitorVarName4 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName5="))              \
			ws.monitorVarName5 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName6="))              \
			ws.monitorVarName6 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName7="))              \
			ws.monitorVarName7 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName8="))              \
			ws.monitorVarName8 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("monitorVarName9="))              \
			ws.monitorVarName9 = getWidgetSettingQString(setting);    \
		else if (setting.startsWith("okButtonName="))                 \
			ws.okButtonName = getWidgetSettingQString(setting);       \
		else if (setting.startsWith("selected="))                     \
			ws.selected = getWidgetSettingBool(setting);              \
		else if (setting.startsWith("sep="))                          \
			ws.sep = getWidgetSettingQString(setting);                \
		else if (setting.startsWith("size="))                         \
			ws.size = getWidgetSettingInt(setting);                   \
		else if (setting.startsWith("stop="))                         \
			ws.stop = getWidgetSettingBool(setting);                  \
		else if (setting.startsWith("stretchColumn="))                \
			ws.stretchColumn = getWidgetSettingInt(setting);          \
		else if (setting.startsWith("tabsToLeft="))                   \
			ws.tabsToLeft = getWidgetSettingBool(setting);            \
		else if (setting.startsWith("tabsToLeftVMargin="))            \
			ws.tabsToLeftVMargin = getWidgetSettingInt(setting);      \
		else if (setting.startsWith("valuesToFooter="))               \
			ws.valuesToFooter = getWidgetSettingBool(setting);        \
		else if (setting.startsWith("verboseTabBar="))                \
			ws.verboseTabBar = getWidgetSettingBool(setting);         \
		else                                                          \
			next_arg_join << setting;                                 \
	}                                                                 \
	next_arg = next_arg_join.join('@');                               \
	next_arg_split.clear();                                           \
	next_arg_join.clear();

#define SWITCH_FORM_WIDGET(NEW_WIDGET)                      \
	if (lastWidgetId == "text-browser")                     \
		setTextInfo(lastTextBrowser);                       \
	else if (lastWidgetId == "text-info")                   \
		setTextInfo(lastTextInfo);                          \
	if (!lastWidgetVar.isEmpty() && lastWidget)             \
		lastWidget->setProperty("guid_var", lastWidgetVar); \
	lastWidgetId = NEW_WIDGET;

#define SET_FORMS_MENU_ITEM_DATA                                                                                 \
	if (menuItemData.count() > 0)                                                                                \
		menuItemName = menuItemData.at(0);                                                                       \
	if (menuItemData.count() > 1)                                                                                \
		menuItemExitCode = menuItemData.at(1).toInt(&ok);                                                        \
	if (menuItemData.count() > 2)                                                                                \
		menuItemCommand = menuItemData.at(2);                                                                    \
	if (menuItemData.count() > 3)                                                                                \
		menuItemCommandPrintOutput = (menuItemData.at(3) == "true" || menuItemData.at(3) == "1") ? true : false; \
	if (menuItemData.count() > 4)                                                                                \
		menuItemIcon = menuItemData.at(4);

#define ADD_WIDGET_TO_FORM(LABEL, WIDGET)                                                            \
	if (lastColumn == "col1") {                                                                      \
		labelCol1 = LABEL;                                                                           \
		if (ws.hideLabel)                                                                            \
			hideCol1Label = true;                                                                    \
		if (col1HSpacer == "before")                                                                 \
			columnsLayout->addStretch();                                                             \
		columnsLayout->addWidget(WIDGET);                                                            \
		if (col1HSpacer == "after")                                                                  \
			columnsLayout->addStretch();                                                             \
		col1HSpacer = "";                                                                            \
		columnsLayout->setAlignment(WIDGET, col1VAlignFlag);                                         \
	} else if (lastColumn == "col2") {                                                               \
		if (!ws.hideLabel) {                                                                         \
			LABEL->setContentsMargins(0, 3, 0, 0);                                                   \
			columnsLayout->addWidget(LABEL);                                                         \
			columnsLayout->setAlignment(LABEL, Qt::AlignTop);                                        \
		}                                                                                            \
		if (col2HSpacer == "before")                                                                 \
			columnsLayout->addStretch();                                                             \
		columnsLayout->addWidget(WIDGET);                                                            \
		if (col2HSpacer == "after")                                                                  \
			columnsLayout->addStretch();                                                             \
		col2HSpacer = "";                                                                            \
		columnsLayout->setAlignment(WIDGET, col2VAlignFlag);                                         \
		col1VAlignFlag = Qt::AlignTop;                                                               \
		col2VAlignFlag = Qt::AlignTop;                                                               \
		columnsContainer = new QWidget();                                                            \
		columnsContainer->setProperty("guid_cols_container", true);                                  \
		columnsContainer->setProperty("guid_separator", dlg->property("guid_separator").toString()); \
		columnsLayout->setContentsMargins(0, 1, 0, 0);                                               \
		columnsContainer->setLayout(columnsLayout);                                                  \
		if (!lastGroupName.isEmpty()) {                                                              \
			if (!hideCol1Label) {                                                                    \
				lastGroupLayout->addRow(labelCol1, columnsContainer);                                \
			} else {                                                                                 \
				lastGroupLayout->addRow(columnsContainer);                                           \
			}                                                                                        \
			lastGroupLayout->setAlignment(columnsContainer, Qt::AlignTop);                           \
		} else if (!lastTabName.isEmpty()) {                                                         \
			if (!hideCol1Label) {                                                                    \
				lastTabLayout->addRow(labelCol1, columnsContainer);                                  \
			} else {                                                                                 \
				lastTabLayout->addRow(columnsContainer);                                             \
			}                                                                                        \
			lastTabLayout->setAlignment(columnsContainer, Qt::AlignTop);                             \
		} else if (addingToHeader) {                                                                 \
			if (!hideCol1Label)                                                                      \
				headerLayout->addRow(labelCol1, columnsContainer);                                   \
			else                                                                                     \
				headerLayout->addRow(columnsContainer);                                              \
		} else if (addingToStatusBar) {                                                              \
			if (!hideCol1Label)                                                                      \
				statusBarLayout->addRow(labelCol1, columnsContainer);                                \
			else                                                                                     \
				statusBarLayout->addRow(columnsContainer);                                           \
		} else if (!hideCol1Label) {                                                                 \
			fl->addRow(labelCol1, columnsContainer);                                                 \
		} else {                                                                                     \
			fl->addRow(columnsContainer);                                                            \
		}                                                                                            \
		if (lastWidgetId == "vspacer")                                                               \
			columnsLayout->setSpacing(0);                                                            \
		lastColumn = "";                                                                             \
		labelCol1 = new QLabel();                                                                    \
		hideCol1Label = false;                                                                       \
	} else if (!lastGroupName.isEmpty()) {                                                           \
		if (!ws.hideLabel) {                                                                         \
			lastGroupLayout->addRow(LABEL, WIDGET);                                                  \
		} else {                                                                                     \
			lastGroupLayout->addRow(WIDGET);                                                         \
		}                                                                                            \
		lastGroupLayout->setAlignment(WIDGET, Qt::AlignTop);                                         \
	} else if (!lastTabName.isEmpty()) {                                                             \
		if (!ws.hideLabel) {                                                                         \
			lastTabLayout->addRow(LABEL, WIDGET);                                                    \
		} else {                                                                                     \
			lastTabLayout->addRow(WIDGET);                                                           \
		}                                                                                            \
		lastTabLayout->setAlignment(WIDGET, Qt::AlignTop);                                           \
	} else if (lastWidgetId == "menu" && lastMenuIsTopMenu) {                                        \
		tml->addRow(WIDGET);                                                                         \
		WIDGET->setStyleSheet("QMenuBar {padding-top: 7px; padding-bottom: 7px;}");                  \
	} else if (addingToHeader) {                                                                     \
		headerLayout->addRow(WIDGET);                                                                \
	} else if (addingToStatusBar) {                                                                  \
		statusBarLayout->addRow(WIDGET);                                                             \
	} else if (!ws.hideLabel) {                                                                      \
		fl->addRow(LABEL, WIDGET);                                                                   \
	} else {                                                                                         \
		fl->addRow(WIDGET);                                                                          \
	}

// End of "define"

/******************************************************************************
 * class InputGuard
 ******************************************************************************/

class InputGuard : public QObject {
public:
	InputGuard()
	    : QObject()
	    , m_checkTimer(0)
	    , m_guardedWidget(NULL) { }
	static void watch(QWidget* w) {
#if QT_VERSION >= 0x050000
		if (qApp->platformName() == "wayland")
			return;
#endif
		if (!s_instance)
			s_instance = new InputGuard;
		w->installEventFilter(s_instance);
	}

protected:
	bool eventFilter(QObject* o, QEvent* e) {
		QWidget* w = static_cast<QWidget*>(o);
		switch (e->type()) {
		case QEvent::FocusIn:
		case QEvent::WindowActivate:
			if (hasActiveFocus(w))
				guard(w);
			break;
		case QEvent::FocusOut:
		case QEvent::WindowDeactivate:
			if (w == m_guardedWidget && !hasActiveFocus(w))
				unguard(w);
			break;
		default:
			break;
		}
		return false;
	}
	void timerEvent(QTimerEvent* te) {
		if (te->timerId() == m_checkTimer && m_guardedWidget)
			check(m_guardedWidget);
		else
			QObject::timerEvent(te);
	}

private:
	bool check(QWidget* w) {
#if QT_VERSION >= 0x050000
		// try to re-grab
		if (!w->window()->windowHandle()->setKeyboardGrabEnabled(true))
			w->releaseKeyboard();
#endif
		if (w == QWidget::keyboardGrabber()) {
			w->setPalette(QPalette());
			return true;
		}
		w->setPalette(QPalette(Qt::white, Qt::red, Qt::white, Qt::black, Qt::gray,
		    Qt::white, Qt::white, Qt::red, Qt::red));
		return false;
	}
	void guard(QWidget* w) {
		w->grabKeyboard();
		if (check(w))
			m_guardedWidget = w;
		if (!m_checkTimer)
			m_checkTimer = startTimer(500);
	}
	bool hasActiveFocus(QWidget* w) {
		return w == QApplication::focusWidget() && w->isActiveWindow();
	}
	void unguard(QWidget* w) {
		Q_ASSERT(m_guardedWidget == w);
		killTimer(m_checkTimer);
		m_checkTimer = 0;
		m_guardedWidget = NULL;
		w->releaseKeyboard();
	}

private:
	int m_checkTimer;
	QWidget* m_guardedWidget;
	static InputGuard* s_instance;
};

InputGuard* InputGuard::s_instance = NULL;

#ifdef WS_X11
#include <QX11Info>
#include <X11/Xlib.h>
#endif

// End of "class InputGuard"

/******************************************************************************
 * class FormScrollArea
 ******************************************************************************/

class FormScrollArea : public QScrollArea {
public:
	FormScrollArea(QFormLayout* formLayout, QWidget* parent)
	    : QScrollArea(parent) {
		QWidget* content = new QWidget();
		QVBoxLayout* contentLayout = new QVBoxLayout(content);
		contentLayout->setContentsMargins(0, 0, 0, 0);
		contentLayout->addLayout(formLayout);
		contentLayout->addStretch();

		// Scroll the form instead of shrinking widgets like texts and lists.
		content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

		setFocusPolicy(Qt::NoFocus);
		setFrameShape(QFrame::NoFrame);
		setWidget(content);
		setWidgetResizable(true);
		content->setAutoFillBackground(false);
		viewport()->setAutoFillBackground(false);

		// The default scroll bar is hard to see on the dialog background, above all when the form is long.
		verticalScrollBar()->setStyleSheet(QString("QScrollBar:vertical {background: %1; border: none; margin: 0; width: %2px;}"
		                                           "QScrollBar::handle:vertical {background: %3; border-radius: 4px; margin: 2px; min-height: 48px;}"
		                                           "QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed {background: %4;}"
		                                           "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {height: 0;}"
		                                           "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {background: none;}")
		        .arg(blendedColor(0.12))
		        .arg(style()->pixelMetric(QStyle::PM_ScrollBarExtent))
		        .arg(blendedColor(0.5), blendedColor(0.7)));

		// The mouse wheel must scroll the form without changing the values under the pointer.
		foreach (QWidget* w, content->findChildren<QWidget*>()) {
			if (qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QAbstractSlider*>(w) || qobject_cast<QTabBar*>(w)) {
				if (!qobject_cast<QScrollBar*>(w)) {
					w->installEventFilter(this);
					if (w->focusPolicy() == Qt::WheelFocus)
						w->setFocusPolicy(Qt::StrongFocus);
				}
			} else if (qobject_cast<QCalendarWidget*>(w)) {
				foreach (QAbstractItemView* view, w->findChildren<QAbstractItemView*>())
					view->viewport()->installEventFilter(this);
			}
		}
	}

	int contentHeight(int width) const {
		int height = widget()->sizeHint().height();
		return widget()->hasHeightForWidth() ? qMax(height, widget()->heightForWidth(width)) : height;
	}

	QSize sizeHint() const {
		return widget()->sizeHint().expandedTo(minimumSizeHint());
	}

	QSize minimumSizeHint() const {
		QSize size = widget()->minimumSizeHint();
		size.rwidth() += style()->pixelMetric(QStyle::PM_ScrollBarExtent);
		size.setHeight(qMin(size.height(), 100));
		return size;
	}

private:
	// Mix of the background and text colors, to follow light and dark themes.
	QString blendedColor(qreal textRatio) const {
		QColor background = palette().color(QPalette::Window);
		QColor text = palette().color(QPalette::WindowText);
		return QColor::fromRgbF(background.redF() * (1 - textRatio) + text.redF() * textRatio,
		    background.greenF() * (1 - textRatio) + text.greenF() * textRatio,
		    background.blueF() * (1 - textRatio) + text.blueF() * textRatio)
		    .name();
	}

protected:
	bool eventFilter(QObject* o, QEvent* e) {
		if (e->type() == QEvent::Wheel && o != widget() && !qobject_cast<QScrollBar*>(o)) {
			e->ignore();
			return true;
		}
		return QScrollArea::eventFilter(o, e);
	}
};

// End of "class FormScrollArea"

/******************************************************************************
 * class FormTextField
 ******************************************************************************/

// QTextEdit or QTextBrowser whose preferred height is the one set with "--field-height". By default,
// Qt prefers the same height for all of them, no matter their maximum height.
template <class T>
class FormTextField : public T {
public:
	QSize sizeHint() const override {
		QSize size = T::sizeHint();
		int height = this->property("guid_text_height").toInt();
		if (height >= 0)
			size.setHeight(height);
		return size;
	}
};

// End of "class FormTextField"

/******************************************************************************
 * class LeftTabBarStyle
 ******************************************************************************/

// Display horizontal names for tabs added to the left. Inspired by:
// https://web.archive.org/web/20211220014206/https://www.qtcentre.org/threads/13293-QTabWidget-customization?p=252492#post252492
class LeftTabBarStyle : public QProxyStyle {
public:
	LeftTabBarStyle(int vMargin)
	    : QProxyStyle()
	    , m_vMargin(vMargin) { }
	QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size, const QWidget* w) const {
		QSize s = QProxyStyle::sizeFromContents(type, option, size, w);
		if (type == QStyle::CT_TabBarTab) {
			// The width will be the height after "s.transpose()".
			s.setWidth(s.width() + m_vMargin);
			s.transpose();
		}
		return s;
	}
	void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* w) const {
		if (element == CE_TabBarTabLabel) {
			if (const QStyleOptionTab* tab = qstyleoption_cast<const QStyleOptionTab*>(option)) {
				QStyleOptionTab optionTab(*tab);
				optionTab.shape = QTabBar::RoundedNorth;
				QProxyStyle::drawControl(element, &optionTab, painter, w);
				return;
			}
		}
		QProxyStyle::drawControl(element, option, painter, w);
	}

private:
	int m_vMargin;
};

// End of "class LeftTabBarStyle"

/******************************************************************************
 * class ReadOnlyColumn
 ******************************************************************************/

class ReadOnlyColumn : public QStyledItemDelegate {
public:
	ReadOnlyColumn(QObject* parent = 0)
	    : QStyledItemDelegate(parent) { }
	virtual QWidget* createEditor(QWidget*, const QStyleOptionViewItem&, const QModelIndex&) const {
		return 0;
	}
};

// End of "class ReadOnlyColumn"

/******************************************************************************
 * typedef
 ******************************************************************************/

typedef QPair<bool, QString> ValuePair;
typedef QPair<QString, QString> Help;
typedef QList<Help> HelpList;
typedef QPair<QString, HelpList> CategoryHelp;
typedef QMap<QString, CategoryHelp> HelpDict;

// End of "typedef"

/******************************************************************************
 * static variables
 ******************************************************************************/

static QFile* gs_stdin = 0;

// End of "static variables"

/******************************************************************************
 * static functions
 ******************************************************************************/

static QSize getQTreeWidgetSize(QTreeWidget** qtw) {
	QTreeWidget* tw = *qtw;
	int rows = 0;
	int height = 2 * tw->frameWidth();
	if (!tw->isHeaderHidden())
		height += tw->header()->sizeHint().height();

	for (int i = 0; i < tw->topLevelItemCount(); ++i) {
		rows += 1;
		QTreeWidgetItem* twi = tw->topLevelItem(i);
		QRect rec = twi->treeWidget()->visualItemRect(twi);
		height += rec.height();
	}

	return QSize(tw->header()->length() + 2 * tw->frameWidth(), height);
}

static QStringList addColumnToListValues(QStringList values, QString addValue, int nbColumns) {
	QStringList result;

	if (!addValue.isEmpty()) {
		int moduloComp = nbColumns - 1;
		if (moduloComp <= 0)
			moduloComp = 1;
		int i = 0;
		foreach (QString v, values) {
			if (i % moduloComp == 0) {
				result << addValue;
			}
			result << v;
			i++;
		}
	} else {
		result = values;
	}

	return result;
}

static void addItems(QTreeWidget* tw, QStringList& values, bool editable, bool checkable, bool icons) {
	QString selectionType = tw->property("guid_list_selection_type").toString();

	for (int i = 0; i < values.count();) {
		QStringList itemValues;
		for (int j = 0; j < tw->columnCount(); ++j) {
			itemValues << values.at(i++);
			if (i == values.count())
				break;
		}

		QTreeWidgetItem* item = new QTreeWidgetItem(tw, itemValues);
		tw->addTopLevelItem(item);

		Qt::ItemFlags flags = item->flags();
		if (editable)
			flags |= Qt::ItemIsEditable;
		item->setFlags(flags);

		if (selectionType == "checklist") {
			QCheckBox* cb = new QCheckBox();
			cb->setContentsMargins(0, 0, 0, 0);
			if (itemValues.at(0).toLower() == "true")
				cb->setCheckState(Qt::Checked);
			else
				cb->setCheckState(Qt::Unchecked);
			cb->setStyleSheet("QCheckBox::indicator {subcontrol-position: center center;}");
			tw->setItemWidget(item, 0, cb);
		} else if (selectionType == "radiolist") {
			QRadioButton* rb = new QRadioButton();
			rb->setContentsMargins(0, 0, 0, 0);
			if (itemValues.at(0).toLower() == "true")
				rb->setChecked(true);
			else
				rb->setChecked(false);
			rb->setStyleSheet("QRadioButton::indicator {subcontrol-position: center center;}");
			tw->setItemWidget(item, 0, rb);
		}
		if (icons)
			item->setIcon(0, QPixmap(item->text(0)));
		if (checkable || icons) {
			item->setData(0, Qt::EditRole, item->text(0));
			item->setText(0, QString());
		}
	}
}

static void buildFormsList(QTreeWidget** tree, GList& list, QStringList& columns, bool& showHeader,
    Qt::ItemFlags& flags, int& height) {
	QTreeWidget* tw = *tree;

	if (!tw)
		return;

	tw->setRootIsDecorated(false);
	int columnCount = columns.count();
	tw->setHeaderHidden(!showHeader);
	if (columns.count()) {
		tw->setColumnCount(columns.count());
		tw->setHeaderLabels(columns);
	} else {
		columnCount = 1;
	}

	list.val = addColumnToListValues(list.val, list.addValue, columnCount);
	QString selectionType = tw->property("guid_list_selection_type").toString();

	for (int i = 0; i < list.val.count();) {
		QStringList itemValues;
		for (int j = 0; j < columnCount; ++j) {
			itemValues << list.val.at(i++);
			if (i == list.val.count())
				break;
		}
		QTreeWidgetItem* item = new QTreeWidgetItem(tw, itemValues);
		tw->addTopLevelItem(item);

		flags |= item->flags();
		item->setFlags(flags);
		item->setTextAlignment(0, Qt::AlignLeft);

		if (selectionType == "checklist") {
			QCheckBox* cb = new QCheckBox();
			cb->setContentsMargins(0, 0, 0, 0);
			if (itemValues.at(0).toLower() == "true")
				cb->setCheckState(Qt::Checked);
			else
				cb->setCheckState(Qt::Unchecked);
			cb->setStyleSheet("QCheckBox::indicator {subcontrol-position: center center;}");
			tw->setItemWidget(item, 0, cb);
		} else if (selectionType == "radiolist") {
			QRadioButton* rb = new QRadioButton();
			rb->setContentsMargins(0, 0, 0, 0);
			if (itemValues.at(0).toLower() == "true")
				rb->setChecked(true);
			else
				rb->setChecked(false);
			rb->setStyleSheet("QRadioButton::indicator {subcontrol-position: center center;}");
			tw->setItemWidget(item, 0, rb);
		}

		if (!selectionType.isEmpty())
			item->setText(0, QString());
	}

	bool roColumnsMark = tw->property("guid_list_read_only_columns_mark").toBool();
	foreach (QString roColumn, tw->property("guid_list_read_only_columns").toString().split('|')) {
		int roColumnIndex = roColumn.toInt() - 1;
		if (roColumnIndex >= 0 && roColumnIndex < columns.count()) {
			tw->setItemDelegateForColumn(roColumnIndex, new ReadOnlyColumn(tw));
			if (roColumnsMark)
				tw->headerItem()->setIcon(roColumnIndex, QIcon(":/locked"));
		}
	}

	int stretchColumn = tw->property("guid_list_stretch_column").toInt();
	if (stretchColumn == -1) {
		tw->header()->setStretchLastSection(false);
	} else if (stretchColumn > 0 && stretchColumn <= columns.count()) {
		tw->header()->setStretchLastSection(false);
		tw->header()->setSectionResizeMode(stretchColumn - 1, QHeaderView::Stretch);
	}

	for (int i = 0; i < columns.count(); ++i)
		tw->resizeColumnToContents(i);

	if (!selectionType.isEmpty())
		tw->header()->setSectionResizeMode(0, QHeaderView::Fixed);

	tw->setStyleSheet(QTREEWIDGET_STYLE);

	if (height >= 0) {
		QSizePolicy twSizePolicy = tw->sizePolicy();
		twSizePolicy.setVerticalPolicy(QSizePolicy::Fixed);
		tw->setSizePolicy(twSizePolicy);
		if (height < getQTreeWidgetSize(&tw).height())
			tw->setFixedHeight(height);
	}

	if (tw->property("guid_list_sortable").toBool()) {
		// Keep the original order until the user clicks on a column header.
		tw->header()->setSortIndicator(-1, Qt::AscendingOrder);
		tw->setSortingEnabled(true);
	}

	list = GList();
	columns.clear();
	showHeader = false;
	flags = Qt::NoItemFlags;
	height = -1;
	*tree = NULL;
}

static ValuePair getFormsWidgetValue(const QWidget* w, const QString& dateFormat,
    const QString& separator, const QString& listColumnSeparator, const QString& listRowSeparator) {
	if (!w || w->property("guid_hide").toBool())
		return ValuePair(false, QString());

	QString var = w->property("guid_var").toString().simplified().replace(" ", "");
	if (!var.isEmpty())
		var += "=";

	IF_IS(QLineEdit) {
		return ValuePair(true, var + t->text());
	}
	else IF_IS(QTreeWidget) {
		if (t->selectionMode() == QAbstractItemView::NoSelection || t->property("guid_list_exclude_from_output").toBool())
			return ValuePair(false, QString());

		QString results = "";
		QString rowValue;
		QString printColumn = t->property("guid_list_print_column").toString();
		QString printMode = t->property("guid_list_print_values_mode").toString();
		QString selectionType = t->property("guid_list_selection_type").toString();
		QList<QTreeWidgetItem*> itemsToCheck;

		if (selectionType == "checklist" || selectionType == "radiolist" || printMode == "all") {
			for (int i = 0; i < t->topLevelItemCount(); ++i) {
				QTreeWidgetItem* item = t->topLevelItem(i);
				itemsToCheck << item;
			}
		} else {
			itemsToCheck = t->selectedItems();
		}

		if (selectionType == "checklist" || selectionType == "radiolist") {
			bool isChecked = false;
			int itemNo = 0;
			foreach (QTreeWidgetItem* item, itemsToCheck) {
				if (selectionType == "checklist") {
					QCheckBox* cb = qobject_cast<QCheckBox*>(t->itemWidget(item, 0));
					isChecked = cb->isChecked();
				} else if (selectionType == "radiolist") {
					QRadioButton* rb = qobject_cast<QRadioButton*>(t->itemWidget(item, 0));
					isChecked = rb->isChecked();
				}

				if (isChecked || printMode == "all") {
					rowValue = "";
					for (int i = 0; i < t->columnCount(); ++i) {
						if (printColumn == "all" || printColumn == QString::number(i + 1)) {
							if (i > 0)
								rowValue += listColumnSeparator;

							if (i == 0) {
								if (isChecked)
									rowValue += "true";
								else
									rowValue += "false";
							} else {
								rowValue += item->text(i);
							}
						}
					}
					if (itemNo > 0)
						results += listRowSeparator;
					results += rowValue;
					itemNo++;
				}
			}
		} else {
			int itemNo = 0;
			foreach (QTreeWidgetItem* item, itemsToCheck) {
				rowValue = "";
				for (int i = 0; i < t->columnCount(); ++i) {
					if (printColumn == "all" || printColumn == QString::number(i + 1)) {
						if (i > 0)
							rowValue += listColumnSeparator;
						rowValue += item->text(i);
					}
				}
				if (itemNo > 0)
					results += listRowSeparator;
				results += rowValue;
				itemNo++;
			}
		}
		return ValuePair(true, var + results);
	}
	else IF_IS(QComboBox) {
		return ValuePair(true, var + t->currentText());
	}
	else IF_IS(QCalendarWidget) {
		if (dateFormat.isNull())
			return ValuePair(true, var + QLocale::system().toString(t->selectedDate(), QLocale::ShortFormat));
		return ValuePair(true, var + t->selectedDate().toString(dateFormat));
	}
	else IF_IS(QCheckBox) {
		return ValuePair(true, t->isChecked() ? var + "true" : var + "false");
	}
	else IF_IS(QSlider) {
		return ValuePair(true, var + QString::number(t->value()));
	}
	else IF_IS(QSpinBox) {
		return ValuePair(true, var + QString::number(t->value()));
	}
	else IF_IS(QDoubleSpinBox) {
		return ValuePair(true, var + QString::number(t->value(), 'f', QLocale::FloatingPointShortest));
	}
	else IF_IS(QTabWidget) {
		QString tabsValue = NULL;
		ValuePair resultPair;
		ValuePair tabPair;

		bool verboseMode = t->property("guid_tab_bar_verbose").toBool();
		QString tabValue = "";
		QString tabValuePrefix = "";
		QString tabValueSuffix = "";
		QString tabSelectionMarker = "";
		bool addTabValue = false;

		for (int i = 0; i < t->count(); ++i) {
			tabValue = "";
			tabValuePrefix = "";
			tabValueSuffix = "";
			tabSelectionMarker = "";
			addTabValue = false;

			QWidget* tab = t->widget(i);

			if (tab && verboseMode) {
				if (i == t->currentIndex())
					tabSelectionMarker = "*";
				tabValuePrefix = "<TAB_START" + tabSelectionMarker + ">" + t->tabText(i) + "</TAB_START" + tabSelectionMarker + ">";
				tabValueSuffix = "<TAB_END" + tabSelectionMarker + ">" + t->tabText(i) + "</TAB_END" + tabSelectionMarker + ">";
			}

			QList<QWidget*> tabChildren = tab->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
			foreach (QWidget* tabChild, tabChildren) {
				if (qstrcmp(tabChild->metaObject()->className(), "QLabel") == 0)
					continue;
				tabPair = getFormsWidgetValue(tabChild, dateFormat, separator, listColumnSeparator, listRowSeparator);
				if (tabPair.first) {
					addTabValue = true;
					if (!tabValue.isEmpty())
						tabValue += separator;
					tabValue += tabPair.second;
				}
			}

			if (addTabValue) {
				if (!tabsValue.isEmpty())
					tabsValue += separator;
				tabsValue += tabValuePrefix + tabValue + tabValueSuffix;
			}
		}

		resultPair = ValuePair(true, tabsValue);
		if (tabsValue.isNull())
			resultPair.first = false;
		else
			resultPair.second = var + resultPair.second;

		return resultPair;
	}
	else IF_IS(QTextEdit) {
		if (!t->isReadOnly()) {
			ValuePair resultPair = ValuePair(true, var + t->toPlainText());
			QString nsep = t->property("guid_text_info_nsep").toString();
			if (!nsep.isEmpty())
				resultPair.second.replace("\n", nsep);
			return resultPair;
		} else {
			return ValuePair(false, QString());
		}
	}
	else IF_IS(QWidget) {
		QString widgetsValue = NULL;
		ValuePair resultPair;
		ValuePair widgetPair;
		if (t->property("guid_list_container").toBool() || t->property("guid_cols_container").toBool() || t->property("guid_entry_container").toBool() || t->property("guid_file_sel_container").toBool() || t->property("guid_scale_container").toBool() || qstrcmp(t->metaObject()->className(), "QGroupBox") == 0) {
			int nbResults = 0;
			QList<QWidget*> wChildren = t->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
			foreach (QWidget* widget, wChildren) {
				if (qstrcmp(widget->metaObject()->className(), "QLabel") == 0)
					continue;
				widgetPair = getFormsWidgetValue(widget, dateFormat, separator, listColumnSeparator, listRowSeparator);
				if (widgetPair.first) {
					if (nbResults > 0) {
						widgetsValue += separator;
					}
					widgetsValue += widgetPair.second;
					nbResults++;
				}
			}
		}
		resultPair = ValuePair(true, widgetsValue);
		if (widgetsValue.isNull())
			resultPair.first = false;
		else
			resultPair.second = var + resultPair.second;
		return resultPair;
	}
	return ValuePair(false, QString());
}

static bool getWidgetSettingBool(QString setting) {
	QString value = setting.toLower().section('=', 1, 1);
	return (value == "1" || value == "true") ? true : false;
}

static int getWidgetSettingInt(QString setting) {
	bool ok;
	int value = setting.section('=', 1, 1).toInt(&ok);
	if (!ok)
		value = -100;
	return value;
}

static QIcon getMenuItemIcon(const QString& icon) {
	if (icon == "false")
		return QIcon();

	if (icon.startsWith(":/") || QFile::exists(icon))
		return QIcon(icon);

	QMetaEnum standardIcons = QMetaEnum::fromType<QStyle::StandardPixmap>();
	bool ok;
	int iconNumber = icon.toInt(&ok);
	if (!ok)
		iconNumber = standardIcons.keyToValue(icon.toLatin1().constData(), &ok);
	if (!ok || !standardIcons.valueToKey(iconNumber))
		iconNumber = QStyle::SP_TitleBarMaxButton;

	return QApplication::style()->standardIcon(QStyle::StandardPixmap(iconNumber));
}

// Usable area of the screen where the dialog will probably be displayed.
static QSize getScreenSize() {
	QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
	if (!screen)
		screen = QGuiApplication::primaryScreen();
	return screen ? screen->availableGeometry().size() : QSize();
}

// The size is in pixels, or in percentage of the screen if it ends with "%".
static int getDialogLength(QString length, int screenLength, bool* ok) {
	if (!length.endsWith("%"))
		return length.toUInt(ok);
	length.chop(1);
	return qRound(length.toUInt(ok) * screenLength / 100.0);
}

// Combo boxes are as wide as their longest value. If it makes the dialog wider than "maxWidth",
// reduce them, starting with the widest one.
static void reduceComboBoxes(QDialog* dialog, int maxWidth, bool onlyAutoWidth) {
	QList<QComboBox*> combos;
	foreach (QComboBox* combo, dialog->findChildren<QComboBox*>()) {
		bool hasWidthInPixels = combo->minimumWidth() > 0 && combo->minimumWidth() == combo->maximumWidth();
		if (!hasWidthInPixels && (!onlyAutoWidth || combo->property("guid_combo_auto_width").toBool()))
			combos << combo;
	}
	std::sort(combos.begin(), combos.end(), [](QComboBox* a, QComboBox* b) {
		return a->sizeHint().width() > b->sizeHint().width();
	});

	foreach (QComboBox* combo, combos) {
		if (dialog->layout()->totalMinimumSize().width() <= maxWidth)
			break;
		combo->setMinimumWidth(combo->fontMetrics().averageCharWidth() * 12);
		if (combo->property("guid_combo_auto_width").toBool())
			combo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

		// The list can be wider than the combo box to display whole values.
		combo->view()->setMinimumWidth(qMin(combo->sizeHint().width(), getScreenSize().width() * 9 / 10));

		// Update the size of all containers (tabs, groups, columns...).
		for (QWidget* container = combo->parentWidget(); container; container = container->parentWidget()) {
			if (container->layout()) {
				container->layout()->invalidate();
				container->layout()->activate();
			}
			container->updateGeometry();
		}
	}
}

static QString getWidgetSettingQString(QString setting) {
	QStringList results = setting.split("=");
	results.removeAt(0);
	return results.join("=");
}

// Some editors empty the file before writing the new content, so "waitIfEmpty" allows to wait a
// little when the file is read just after a change.
static QString getFileContent(const QString& filePath, bool waitIfEmpty = false) {
	QByteArray content;
	int timer = waitIfEmpty ? 500 : 0;
	QTextCodec::setCodecForLocale(QTextCodec::codecForName("UTF-8"));

	while (true) {
		QFile file(filePath);
		if (file.open(QIODevice::ReadOnly)) {
			content = file.readAll();
			file.close();
		}

		if (!content.isEmpty() || timer <= 0)
			break;

		timer = timer - 20;
		QThread::msleep(20);
	}

	while (content.right(1) == "\n")
		content.chop(1);

	return QString::fromUtf8(content);
}

static GList listValuesFromFile(QString data, bool waitIfEmpty = false) {
	GList list = GList();
	QStringList data_join;
	QStringList data_split = data.split('@');
	foreach (QString setting, data_split) {
		if (setting.startsWith("addValue="))
			list.addValue = getWidgetSettingQString(setting);
		else if (setting.startsWith("monitor="))
			list.monitorFile = getWidgetSettingBool(setting);
		else if (setting.startsWith("sep=")) {
			list.fileSep = getWidgetSettingQString(setting);
		} else
			data_join << setting;
	}
	if (list.fileSep.isEmpty())
		list.fileSep = "\n";
	list.filePath = data_join.join('@');
	if (QFile::exists(list.filePath))
		list.val = getFileContent(list.filePath, waitIfEmpty).trimmed().replace(QRegExp("[\r\n]+"), list.fileSep).split(list.fileSep);
	return list;
}

static bool pathTester(QString filePath) {
	bool fileExists = false;
	int timer = 500;

	while (timer > 0) {
		if (QFile::exists(filePath)) {
			fileExists = true;

			break;
		}

		timer = timer - 20;
		QThread::msleep(20);
	}

	return fileExists;
}

static QByteArray readStdInLines(bool waitForEnd, bool& isEnd) {
#ifdef Q_OS_UNIX
	// The functions of "QFile" either block until the end of the file or keep in a buffer lines for
	// which the socket notifier won't be activated, so data is read directly. Only complete lines
	// are returned, except at the end of the file.
	static QByteArray data;
	static char buffer[65536];
	const int maxSize = 1024 * 1024; // Don't freeze the dialog if data is received continuously.
	int size = 0;
	isEnd = false;

	while (size < maxSize) {
		pollfd fd = { gs_stdin->handle(), POLLIN, 0 };
		if (::poll(&fd, 1, 0) <= 0)
			break;

		const ssize_t readSize = ::read(gs_stdin->handle(), buffer, sizeof(buffer));
		if (readSize <= 0) {
			isEnd = readSize == 0 || (errno != EAGAIN && errno != EINTR);
			break;
		}

		data.append(buffer, readSize);
		size += readSize;
	}

	const int linesSize = isEnd ? data.size() : (waitForEnd ? 0 : data.lastIndexOf('\n') + 1);
	const QByteArray lines = data.left(linesSize);
	data.remove(0, linesSize);
	return lines;
#else
	const QByteArray lines = waitForEnd ? gs_stdin->readAll() : gs_stdin->readLine();
	isEnd = lines.isEmpty();
	return lines;
#endif
}

static void setGroup(QGroupBox*& group, QFormLayout*& layout, QLabel* groupLabel, QString& lastGroupName) {
	if (groupLabel)
		layout->addRow(groupLabel, group);
	else
		layout->addRow(group);

	group = nullptr;
	lastGroupName = "";
}

static void setTabBar(QTabWidget*& tabBar, QFormLayout*& layout, QLabel* tabBarLabel, QString& tabName, int& tabIndex) {
	if (tabBarLabel)
		layout->addRow(tabBarLabel, tabBar);
	else
		layout->addRow(tabBar);

	tabBar = new QTabWidget();
	tabBar->setProperty("guid_tab_bar_verbose", false);
	tabBar->setStyleSheet(QTABBAR_STYLE);
	tabName = "";
	tabIndex = -1;
}

static void setText(QLabel* text, const QString& fileChanged = QString()) {
	QString textTemplate = text->property("guid_text_content").toString();
	QString textContent = textTemplate;
	QString defaultTextContent = textTemplate;

	if (!text->property("guid_text_markers_set").toBool()) {
		for (int i = 1; i < 10; ++i) {
			QString propDefMarkerVal = "guid_text_def_marker_val_" + QString::number(i);
			QString defMarkerVal = text->property(propDefMarkerVal.toStdString().c_str()).toString();
			if (defMarkerVal.isEmpty())
				defMarkerVal = "(?)";
			defaultTextContent.replace("GUID_MARKER_" + QString::number(i), defMarkerVal);
		}

		text->setText(defaultTextContent);
		text->setProperty("guid_text_markers_set", true);
	}

	for (int i = 1; i < 10; ++i) {
		QString propDefMarkerVal = "guid_text_def_marker_val_" + QString::number(i);
		QString defMarkerVal = text->property(propDefMarkerVal.toStdString().c_str()).toString();
		if (defMarkerVal.isEmpty())
			defMarkerVal = "(?)";

		QString propMarkerFile = "guid_text_monitor_marker_file_" + QString::number(i);
		QString filePath = text->property(propMarkerFile.toStdString().c_str()).toString();

		if (!filePath.isEmpty()) {
			if (QFile::exists(filePath)) {
				QString newValue = getFileContent(filePath, filePath == fileChanged);
				QString propMonitorVarName = "guid_text_monitor_var_name_" + QString::number(i);
				QString monitorVarName = text->property(propMonitorVarName.toStdString().c_str()).toString();
				bool varFound = false;
				if (!monitorVarName.isEmpty()) {
					newValue.replace(QRegExp("[\r\n]+"), "\n");
					QStringList newValueLines = newValue.split("\n");
					foreach (QString line, newValueLines) {
						QString varName = line.section('=', 0, 0);
						if (varName == monitorVarName) {
							varFound = true;
							newValue = line.section('=', 1, 1);
							break;
						}
					}
					if (!varFound)
						newValue = "";
				}

				if (newValue.isEmpty())
					newValue = defMarkerVal;

				textContent.replace("GUID_MARKER_" + QString::number(i), newValue);
			}
		}
	}

	if (text->text() != textContent)
		text->setText(textContent);
}

static void setTextInfo(QTextEdit* textInfo, bool waitIfEmpty = false) {
	QString filename = textInfo->property("guid_text_filename").toString();
	bool isReadOnly = textInfo->property("guid_text_read_only").toBool();
	bool isUrl = textInfo->property("guid_text_is_url").toBool();
	QString format = textInfo->property("guid_text_format").toString();
	QString curlPath = textInfo->property("guid_text_curl_path").toString();
	int heightToSet = textInfo->property("guid_text_height").toInt();

	textInfo->setReadOnly(isReadOnly);
	textInfo->setAcceptRichText(format != "plain");
	if (textInfo->isReadOnly()) {
		QPalette pal = textInfo->viewport()->palette();
		for (int i = 0; i < 3; ++i) { // Disabled, Active, Inactive, Normal
			QPalette::ColorGroup cg = (QPalette::ColorGroup) i;
			pal.setColor(cg, QPalette::Base, pal.color(cg, QPalette::Window));
			pal.setColor(cg, QPalette::Text, pal.color(cg, QPalette::WindowText));
		}
		textInfo->viewport()->setPalette(pal);
		textInfo->viewport()->setAutoFillBackground(false);
		textInfo->setFrameStyle(QFrame::NoFrame);
	}

	if (isUrl) {
		if (curlPath.isEmpty())
			curlPath = "curl";
		QProcess* curl = new QProcess;
		QObject::connect(curl, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [=]() {
			QByteArray content = curl->readAllStandardOutput();
			while (content.right(1) == "\n")
				content.chop(1);
			if (format == "html")
				textInfo->setHtml(QString::fromLocal8Bit(content));
			else if (format == "plain")
				textInfo->setPlainText(QString::fromLocal8Bit(content));
			else
				textInfo->setText(QString::fromLocal8Bit(content));
			delete curl;
		});
		curl->start(curlPath, QStringList() << "-L" << "-s" << filename);
	} else if (QFile::exists(filename)) {
		QString content = getFileContent(filename, waitIfEmpty);
		if (format == "html")
			textInfo->setHtml(content);
		else if (format == "plain")
			textInfo->setPlainText(content);
		else
			textInfo->setText(content);
	}

	// The height is computed on a copy, without line wrapping, because the field width isn't known yet.
	QScopedPointer<QTextDocument> document(textInfo->document()->clone());
	document->setDefaultFont(textInfo->document()->defaultFont());
	document->setTextWidth(-1);
	QMargins contentsMargins = textInfo->contentsMargins();
	int currentHeight = qCeil(document->size().height()) + contentsMargins.top() + contentsMargins.bottom();

	if (!isUrl && format != "html")
		textInfo->setMaximumHeight(currentHeight);

	if (heightToSet >= 0 && (heightToSet < currentHeight || !isReadOnly || format == "html" || isUrl))
		textInfo->setMaximumHeight(heightToSet);
	textInfo->updateGeometry();
}

// End of "static functions"

/******************************************************************************
 * public
 ******************************************************************************/

Guid::Guid(int& argc, char** argv)
    : QApplication(argc, argv)
    , m_alwaysOnTop(false)
    , m_closeToSysTray(false)
    , m_dialog(NULL)
    , m_fontSize(-1)
    , m_hasTimeout(false)
    , m_modal(false)
    , m_noFocus(false)
    , m_noTaskbar(false)
    , m_notificationId(0)
    , m_okCommand("")
    , m_okCommandToFooter(false)
    , m_okKeepOpen(false)
    , m_okValuesToFooter(false)
    , m_padding(-1)
    , m_parentWindow(0)
    , m_prefixErr("")
    , m_prefixOk("")
    , m_selectableLabel(false)
    , m_spacing(-1)
    , m_sysTray(NULL)
    , m_sysTrayMsg(false)
    , m_timeout(0)
    , m_type(Invalid) {
	QStringList argList = QCoreApplication::arguments(); // arguments() is slow
	m_zenity = argList.at(0).endsWith("zenity");
	// make canonical list
	QStringList args;
	if (argList.at(0).endsWith("-askpass")) {
		argList.removeFirst();
		args << "--title" << tr("Enter Password") << "--password" << "--prompt" << argList.join(' ');
	} else {
		for (int i = 1; i < argList.count(); ++i) {
			if (argList.at(i).startsWith("--")) {
				int split = argList.at(i).indexOf('=');
				if (split > -1) {
					args << argList.at(i).left(split) << argList.at(i).mid(split + 1);
				} else {
					args << argList.at(i);
				}
			} else {
				args << argList.at(i);
			}
		}
	}
	argList.clear();

	if (!readGeneral(args))
		return;

	if (!m_fontFamily.isEmpty() || m_fontSize > 0 || !m_fontAntialias.isEmpty() || !m_fontHinting.isEmpty()) {
		QFont appFont = QApplication::font();
		if (!m_fontFamily.isEmpty())
			appFont.setFamily(m_fontFamily);
		if (m_fontSize > 0)
			appFont.setPointSizeF(m_fontSize);

		if (m_fontAntialias == "prefer")
			appFont.setStyleStrategy(QFont::PreferAntialias);
		else if (m_fontAntialias == "no")
			appFont.setStyleStrategy(QFont::NoAntialias);
		else if (m_fontAntialias == "no-subpixel")
			appFont.setStyleStrategy(QFont::NoSubpixelAntialias);

		if (m_fontHinting == "full")
			appFont.setHintingPreference(QFont::PreferFullHinting);
		else if (m_fontHinting == "no")
			appFont.setHintingPreference(QFont::PreferNoHinting);
		else if (m_fontHinting == "vertical")
			appFont.setHintingPreference(QFont::PreferVerticalHinting);

		QApplication::setFont(appFont);
	}

	if (!m_colorPrimary.isEmpty())
		setColors();

	char error = 1;
	foreach (const QString& arg, args) {
		if (arg == "--calendar") {
			m_type = Calendar;
			error = showCalendar(args);
		} else if (arg == "--entry") {
			m_type = Entry;
			error = showEntry(args);
		} else if (arg == "--error") {
			m_type = Error;
			error = showMessage(args, 'e');
		} else if (arg == "--info") {
			m_type = Info;
			error = showMessage(args, 'i');
		} else if (arg == "--file-selection") {
			m_type = FileSelection;
			error = showFileSelection(args);
		} else if (arg == "--image") {
			m_type = Image;
			error = showImage(args);
		} else if (arg == "--list") {
			m_type = List;
			error = showList(args);
		} else if (arg == "--notification") {
			m_type = Notification;
			error = showNotification(args);
		} else if (arg == "--progress") {
			m_type = Progress;
			error = showProgress(args);
		} else if (arg == "--question") {
			m_type = Question;
			error = showMessage(args, 'q');
		} else if (arg == "--warning") {
			m_type = Warning;
			error = showMessage(args, 'w');
		} else if (arg == "--scale") {
			m_type = Scale;
			error = showScale(args);
		} else if (arg == "--text-info") {
			m_type = TextInfo;
			error = showText(args);
		} else if (arg == "--color-selection") {
			m_type = ColorSelection;
			error = showColorSelection(args);
		} else if (arg == "--font-selection") {
			m_type = FontSelection;
			error = showFontSelection(args);
		} else if (arg == "--password") {
			m_type = Password;
			error = showPassword(args);
		} else if (arg == "--forms") {
			m_type = Forms;
			error = showForms(args);
		}
		if (error != 1) {
			break;
		}
	}

	if (error) {
		if (m_type == Invalid) {
			QOUT_ERR
			qOutErr << m_prefixErr + "you must specify a dialog type. See \"guid --help\" for details." << Qt::endl;
		}
		QMetaObject::invokeMethod(this, "exitGuid", Qt::QueuedConnection, Q_ARG(int, 2));
		return;
	}

	if (m_dialog) {
		// close on ctrl+return in addition to ctrl+enter
		QAction* shortAccept = new QAction(m_dialog);
		m_dialog->addAction(shortAccept);
		shortAccept->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_Return));
		QDialogButtonBox* btns = m_type == Forms ? m_dialog->findChild<QDialogButtonBox*>() : NULL;
		if (btns && btns->button(QDialogButtonBox::Ok))
			connect(shortAccept, SIGNAL(triggered()), btns->button(QDialogButtonBox::Ok), SLOT(click()));
		else
			connect(shortAccept, SIGNAL(triggered()), m_dialog, SLOT(accept()));

		// workaround for #21 - since QWidget is now merely bitrot, QDialog closes,
		// but does not reject on the escape key (unlike announced in the specific section of the API)
		QAction* shortReject = new QAction(m_dialog);
		m_dialog->addAction(shortReject);
		shortReject->setShortcut(QKeySequence(Qt::Key_Escape));
		connect(shortReject, SIGNAL(triggered()), m_dialog, SLOT(reject()));

		m_dialog->setWindowModality(m_modal ? Qt::ApplicationModal : Qt::NonModal);
		if (!m_caption.isNull())
			m_dialog->setWindowTitle(m_caption);
		if (!m_icon.isNull())
			m_dialog->setWindowIcon(QIcon(m_icon));
		QDialogButtonBox* box = m_dialog->findChild<QDialogButtonBox*>();
		if (box && !m_ok.isNull()) {
			QPushButton* btn = box->button(QDialogButtonBox::Ok);
			// The name may already be set by the selected tab in forms.
			if (btn && btn->property("guid_ok_button_default_name").isNull())
				btn->setText(m_ok);
		}
		if (box && !m_cancel.isNull()) {
			if (QPushButton* btn = box->button(QDialogButtonBox::Cancel))
				btn->setText(m_cancel);
		}
		if (m_parentWindow) {
#ifdef WS_X11
			m_dialog->setAttribute(Qt::WA_X11BypassTransientForHint);
			XSetTransientForHint(QX11Info::display(), m_dialog->winId(), m_parentWindow);
#endif
		}
	}
}

void Guid::printHelp(const QString& category) {
	static HelpDict helpDict = createHelpDict();

	QString main_separator = "#########################################################################################";
	QString secondary_separator = "-----------------------------------------------------------------------------------------";

	QStringList helpGeneralCats = { "help", "misc", "general", "application" };
	QStringList helpWidgetCats = { "calendar", "color-selection", "entry", "error", "file-selection",
		"font-selection", "forms", "image", "info", "list", "notification", "password",
		"progress", "scale", "text-info", "warning" };
	QStringList helpCatsToDisplay = helpGeneralCats;

	if (category == "all") {
		helpCatsToDisplay << helpWidgetCats;
	} else if (helpDict.contains(category)) {
		helpCatsToDisplay << category;
	}

	printf("\nUsage: guid [OPTION ...]\n");

	for (int i = 0; i < helpCatsToDisplay.count(); ++i) {
		QString catName = helpCatsToDisplay.at(i);

		printf("\n%s\n# %s\n%s\n\n", qPrintable(main_separator),
		    qPrintable(helpDict[catName].first),
		    qPrintable(main_separator));

		foreach (const Help& help, helpDict[catName].second) {
			QString helpArgument = help.first;
			QString helpDescription = help.second;

			if (helpArgument.isEmpty() && helpDescription.isEmpty()) {
				printf("%s\n", qPrintable(secondary_separator));
			} else {
				helpDescription = "    " + helpDescription;
				helpDescription.replace("\n", "\n    ");
				printf("%s\n%s\n", qPrintable(help.first), qPrintable(helpDescription));
			}
		}
	}

	return;
}

// End of "public"

/******************************************************************************
 * private slots
 ******************************************************************************/

void Guid::addListRow() {
	QTreeWidget* list = sender()->parent()->findChild<QTreeWidget*>();
	if (list && list->topLevelItemCount() > 0) {
		QTreeWidgetItem* firstItem = list->topLevelItem(0);
		QTreeWidgetItem* newItem = firstItem->clone();
		list->addTopLevelItem(newItem);
		list->setCurrentItem(newItem);
		list->scrollToItem(newItem);
		for (int i = 0; i < newItem->columnCount(); ++i) {
			newItem->setText(i, QString());
		}

		QWidget* firstItemWidget = list->itemWidget(firstItem, 0);
		if (firstItemWidget) {
			if (qstrcmp(firstItemWidget->metaObject()->className(), "QCheckBox") == 0) {
				QCheckBox* cb = new QCheckBox();
				cb->setContentsMargins(0, 0, 0, 0);
				cb->setCheckState(Qt::Unchecked);
				cb->setStyleSheet("QCheckBox::indicator {subcontrol-position: center center;}");
				list->setItemWidget(newItem, 0, cb);
			} else if (qstrcmp(firstItemWidget->metaObject()->className(), "QRadioButton") == 0) {
				QRadioButton* rb = new QRadioButton();
				rb->setContentsMargins(0, 0, 0, 0);
				rb->setChecked(false);
				rb->setStyleSheet("QRadioButton::indicator {subcontrol-position: center center;}");
				list->setItemWidget(newItem, 0, rb);
			}
		}
	}
}

void Guid::afterTabBarClick(int i) {
	QTabWidget* tabBar = static_cast<QTabWidget*>(sender());
	if (m_dialog && tabBar && tabBar->widget(i))
		updateOkButton(m_dialog, tabBar->widget(i));
}

void Guid::afterCloseButtonClick() {
	exitGuid(1);
}

void Guid::afterMenuClick() {
	QOUT

	    QString menuItemName
	    = sender()->property("guid_menu_item_name").toString();
	int menuItemExitCode = sender()->property("guid_menu_item_exit_code").toInt();
	QString menuItemCommand = sender()->property("guid_menu_item_command").toString();
	bool menuItemCommandPrintOutput = sender()->property("guid_menu_item_command_print_output").toBool();

	QString output = QString("%1MENU_CLICKED_DATA_START|name=%2|exitCode=%3|command=%4|commandPrintOutput=%5|commandOutput=")
	                     .arg(m_prefixOk)
	                     .arg(menuItemName)
	                     .arg(QString::number(menuItemExitCode))
	                     .arg(menuItemCommand)
	                     .arg(QString::number(menuItemCommandPrintOutput));

	qOut << output;

	if (menuItemCommand.isEmpty() || !menuItemCommandPrintOutput) {
		qOut << "|MENU_CLICKED_DATA_END" << Qt::endl;
	}

	if (!menuItemCommand.isEmpty()) {
		QStringList commandArgs = menuItemCommand.split("<>");
		QString commandExec = commandArgs[0];
		commandArgs.removeFirst();
		QProcess* process = new QProcess;

		bool guidShowMsg = false;
		QMessageBox* guidMsgBox = new QMessageBox();
		Qt::WindowFlags flags = guidMsgBox->windowFlags();
		flags |= Qt::WindowStaysOnTopHint;
		guidMsgBox->setWindowFlags(flags);
		QString guidMsg = "";

		if (commandExec == "guidInfo" || commandExec == "guidWarning" || commandExec == "guidError") {
			guidShowMsg = true;
			guidMsgBox->setWindowTitle(menuItemName);
			guidMsgBox->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::TextSelectableByMouse);

			if (commandExec == "guidInfo")
				guidMsgBox->setIcon(QMessageBox::Information);
			else if (commandExec == "guidWarning")
				guidMsgBox->setIcon(QMessageBox::Warning);
			else if (commandExec == "guidError")
				guidMsgBox->setIcon(QMessageBox::Critical);

			guidMsg = commandArgs.join("\n");
			guidMsgBox->setText(guidMsg);
		}

		if (menuItemCommandPrintOutput) {
			if (guidShowMsg) {
				qOut << guidMsg << "|MENU_CLICKED_DATA_END" << Qt::endl;
				guidMsgBox->show();
			} else {
				connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [=]() {
					QString commandOutput = QString::fromLocal8Bit(process->readAllStandardOutput());
					QOUT
					        qOut
					    << commandOutput << "|MENU_CLICKED_DATA_END";
					delete process;
				});
				process->start(commandExec, commandArgs);
				qOut << Qt::endl;
			}
		} else if (guidShowMsg) {
			guidMsgBox->show();
		} else {
			process->startDetached(commandExec, commandArgs);
		}
	}

	if (menuItemExitCode >= 0 && menuItemExitCode <= 255) {
		QSystemTrayIcon* sysTrayIcon = static_cast<QSystemTrayIcon*>(m_sysTray);
		if (sysTrayIcon)
			sysTrayIcon->hide();
		exit(menuItemExitCode);
	}
}

void Guid::dialogFinished(int status) {
	QOUT
	    QOUT_ERR

	    if (m_type == FileSelection) {
		QFileDialog* dlg = static_cast<QFileDialog*>(sender());
		QVariantList l;
		for (int i = 0; i < dlg->sidebarUrls().count(); ++i)
			l << dlg->sidebarUrls().at(i);
		QSettings settings("guid");
		settings.setValue("Bookmarks", l);
		settings.setValue("FileDetails", dlg->viewMode() == QFileDialog::Detail);
	}

	if (!(status == QDialog::Accepted || status == QMessageBox::Ok || status == QMessageBox::Yes)) {
#ifdef Q_OS_UNIX
		if (sender()->property("guid_autokill_parent").toBool()) {
			::kill(getppid(), 15);
		}
#endif
		bool minimize = false;
		if (m_closeToSysTray && m_sysTray && m_type == Forms) {
			minimize = true;
		}
		exitGuid(4, minimize);
		return;
	}

	switch (m_type) {
	case Question:
	case Warning:
	case Info:
	case Error:
	case Progress:
	case Notification:
	case Image:
		break;
	case Calendar: {
		QString dateFormat = sender()->property("guid_date_format").toString();
		QDate date = sender()->findChild<QCalendarWidget*>()->selectedDate();
		if (dateFormat.isEmpty())
			qOut << m_prefixOk + QLocale::system().toString(date, QLocale::ShortFormat) << Qt::endl;
		else
			qOut << m_prefixOk + date.toString(dateFormat) << Qt::endl;
		break;
	}
	case Entry: {
		QInputDialog* dlg = static_cast<QInputDialog*>(sender());
		if (dlg->inputMode() == QInputDialog::DoubleInput) {
			qOut << m_prefixOk + QLocale::c().toString(dlg->doubleValue(), 'f', 2) << Qt::endl;
		} else if (dlg->inputMode() == QInputDialog::IntInput) {
			qOut << m_prefixOk + QString::number(dlg->intValue()) << Qt::endl;
		} else {
			qOut << m_prefixOk + dlg->textValue() << Qt::endl;
		}
		break;
	}
	case Password: {
		QLineEdit *username = sender()->findChild<QLineEdit*>("guid_username"),
		          *password = sender()->findChild<QLineEdit*>("guid_password");
		QString result;
		if (username)
			result = username->text() + '|';
		if (password)
			result += password->text();
		qOut << m_prefixOk + result << Qt::endl;
		break;
	}
	case FileSelection: {
		QStringList files = static_cast<QFileDialog*>(sender())->selectedFiles();
		qOut << m_prefixOk + files.join(sender()->property("guid_separator").toString()) << Qt::endl;
		break;
	}
	case ColorSelection: {
		QColorDialog* dlg = static_cast<QColorDialog*>(sender());
		qOut << m_prefixOk + dlg->selectedColor().name() << Qt::endl;
		QVariantList l;
		for (int i = 0; i < dlg->customCount(); ++i)
			l << dlg->customColor(i).rgba();
		QSettings("guid").setValue("CustomPalette", l);
		break;
	}
	case FontSelection: {
		QFontDialog* dlg = static_cast<QFontDialog*>(sender());
		QFont fnt = dlg->selectedFont();
		int size = fnt.pointSize();
		if (size < 0)
			size = fnt.pixelSize();

		// crude mapping of Qt's random enum to xft's random category
		QString weight = "medium";
		if (fnt.weight() < 35)
			weight = "light";
		else if (fnt.weight() > 85)
			weight = "black";
		else if (fnt.weight() > 70)
			weight = "bold";
		else if (fnt.weight() > 60)
			weight = "demibold";

		QString slant = "roman";
		if (fnt.style() == QFont::StyleItalic)
			slant = "italic";
		else if (fnt.style() == QFont::StyleOblique)
			slant = "oblique";

		QString font = sender()->property("guid_fontpattern").toString();
		font = font.arg(fnt.family()).arg(size).arg(weight).arg(slant);
		qOut << m_prefixOk + font << Qt::endl;
		break;
	}
	case TextInfo: {
		QTextEdit* te = sender()->findChild<QTextEdit*>();
		if (te && !te->isReadOnly()) {
			qOut << m_prefixOk + te->toPlainText() << Qt::endl;
		}
		break;
	}
	case Scale: {
		QSlider* sld = sender()->findChild<QSlider*>();
		if (sld) {
			qOut << m_prefixOk + QString::number(sld->value()) << Qt::endl;
		}
		break;
	}
	case List: {
		QTreeWidget* tw = sender()->findChild<QTreeWidget*>();
		QStringList result;
		if (tw) {
			if (tw->selectionMode() == QAbstractItemView::NoSelection)
				break;

			QString rowValue;
			QString listColumnSeparator = sender()->property("guid_list_column_separator").toString();
			QString printColumn = tw->property("guid_list_print_column").toString();
			QString printMode = tw->property("guid_list_print_values_mode").toString();
			QString selectionType = tw->property("guid_list_selection_type").toString();
			QList<QTreeWidgetItem*> itemsToCheck;

			if (selectionType == "checklist" || selectionType == "radiolist" || printMode == "all") {
				for (int i = 0; i < tw->topLevelItemCount(); ++i) {
					QTreeWidgetItem* item = tw->topLevelItem(i);
					itemsToCheck << item;
				}
			} else {
				itemsToCheck = tw->selectedItems();
			}

			if (selectionType == "checklist" || selectionType == "radiolist") {
				bool isChecked = false;
				foreach (QTreeWidgetItem* twi, itemsToCheck) {
					if (selectionType == "checklist") {
						QCheckBox* cb = qobject_cast<QCheckBox*>(tw->itemWidget(twi, 0));
						isChecked = cb->isChecked();
					} else if (selectionType == "radiolist") {
						QRadioButton* rb = qobject_cast<QRadioButton*>(tw->itemWidget(twi, 0));
						isChecked = rb->isChecked();
					}

					if (isChecked || printMode == "all") {
						rowValue = "";
						for (int i = 0; i < tw->columnCount(); ++i) {
							if (printColumn == "all" || printColumn == QString::number(i + 1)) {
								if (i > 0)
									rowValue += listColumnSeparator;

								if (i == 0) {
									if (isChecked)
										rowValue += "true";
									else
										rowValue += "false";
								} else {
									rowValue += twi->text(i);
								}
							}
						}
						result << rowValue;
					}
				}
			} else {
				foreach (QTreeWidgetItem* twi, itemsToCheck) {
					rowValue = "";
					for (int i = 0; i < tw->columnCount(); ++i) {
						if (printColumn == "all" || printColumn == QString::number(i + 1)) {
							if (i > 0)
								rowValue += listColumnSeparator;
							rowValue += twi->text(i);
						}
					}
					result << rowValue;
				}
			}
		}
		qOut << m_prefixOk + result.join(sender()->property("guid_separator").toString()) << Qt::endl;
		break;
	}
	case Forms: {
		printForms();
		break;
	}
	default:
		qOutErr << m_prefixErr + "unhandled output" << m_type << Qt::endl;
		break;
	}
	exitGuid(0);
}

void Guid::exitGuid(int exitCode, bool minimize) {
	if (minimize) {
		// Cancel the exit process
		showDialog();
		// Minimize window
		QTimer* qtimer = new QTimer(this);
		qtimer->singleShot(10, this, SLOT(minimizeDialog()));
		qtimer->deleteLater();
	} else {
		QSystemTrayIcon* sysTrayIcon = static_cast<QSystemTrayIcon*>(m_sysTray);
		if (sysTrayIcon)
			sysTrayIcon->hide();
		exit(exitCode);
	}
}

void Guid::finishProgress() {
	Q_ASSERT(m_type == Progress);
	QProgressDialog* dlg = static_cast<QProgressDialog*>(m_dialog);
	if (dlg->property("guid_autoclose").toBool())
		QTimer::singleShot(250, this, SLOT(quitDialog()));
	else {
		dlg->setRange(0, 101);
		dlg->setValue(100);
		disconnect(dlg, SIGNAL(canceled()), dlg, SLOT(reject()));
		connect(dlg, SIGNAL(canceled()), dlg, SLOT(accept()));
		dlg->setCancelButtonText(m_ok.isNull() ? tr("Ok") : m_ok);
		if (QPushButton* btn = dlg->findChild<QPushButton*>())
			btn->show();
	}
}

void Guid::imageMenu(const QPoint& pos) {
	QMenu* menu = new QMenu();

	QAction* actionClose = new QAction(tr("Close"), menu);
	actionClose->setIcon(QApplication::style()->standardIcon(QStyle::SP_DialogCloseButton));
	connect(actionClose, SIGNAL(triggered()), this, SLOT(quitDialog()));

	menu->addAction(actionClose);
	menu->exec(static_cast<QWidget*>(sender())->mapToGlobal(pos));
}

void Guid::listMenu(const QPoint& pos) {
	QTreeWidget* tw = static_cast<QTreeWidget*>(sender());
	if (!tw)
		return;

	QTreeWidgetItem* twi = tw->itemAt(pos);
	if (!twi)
		return;

	int copyColumn = tw->property("guid_list_copy_column").toInt();

	QMenu* menu = new QMenu();

	QAction* actionCopy = new QAction(tr("Copy"), menu);
	QIcon actionIcon = QApplication::style()->standardIcon(QStyle::SP_FileIcon);
	actionCopy->setIcon(actionIcon);
	connect(actionCopy, &QAction::triggered, [=]() {
		QString newClipContent = "";
		if (copyColumn > 0 && copyColumn <= twi->columnCount()) {
			newClipContent = twi->text(copyColumn - 1);
		} else {
			for (int i = 0; i < twi->columnCount(); ++i) {
				if (!newClipContent.isEmpty())
					newClipContent += ",";
				newClipContent += twi->text(i);
			}
		}

		if (!newClipContent.isEmpty()) {
			QClipboard* clip = QGuiApplication::clipboard();
			clip->setText(newClipContent);
		}
	});

	menu->addAction(actionCopy);
	menu->exec(tw->viewport()->mapToGlobal(pos));
}

void Guid::minimizeDialog() {
	QDialog* dlg = static_cast<QDialog*>(m_dialog);
	QSystemTrayIcon* sysTrayIcon = static_cast<QSystemTrayIcon*>(m_sysTray);
	if (dlg && sysTrayIcon) {
		if (!m_sysTrayMsg) {
			QMessageBox* msgBox = new QMessageBox(dlg);
			msgBox->setTextInteractionFlags(Qt::TextSelectableByMouse);
			msgBox->setWindowTitle("Dialog in the system tray");
			msgBox->setIcon(QMessageBox::Information);
			msgBox->setText("The dialog will keep running in the system tray. You can click on its icon to open the dialog again or to close it.");
			m_sysTrayMsg = true;
		}
		dlg->hide();
		setSysTrayAction("Minimize", false);
		setSysTrayAction("Show", true);
	}
}

void Guid::printFormsAfterOKClick() {
	QFileDialog* dialog = static_cast<QFileDialog*>(m_dialog);
	QGroupBox* footer = dialog->findChild<QGroupBox*>("dialogFooter", Qt::FindDirectChildrenOnly);
	bool ok;

	// Print current forms values
	QString values = printForms();
	if (m_okValuesToFooter && footer)
		updateFooterContent(footer, values);

	// Clear forms values

	QList<QLineEdit*> entries = dialog->findChildren<QLineEdit*>();
	foreach (QLineEdit* entry, entries) {
		entry->clear();
	}

	QList<QTextEdit*> textEntries = dialog->findChildren<QTextEdit*>();
	foreach (QTextEdit* textEntry, textEntries) {
		if (!textEntry->isReadOnly())
			textEntry->clear();
	}

	QList<QCheckBox*> cb = dialog->findChildren<QCheckBox*>();
	foreach (QCheckBox* cbi, cb) {
		if (cbi->property("guid_checkbox_default").toString() == "checked")
			cbi->setCheckState(Qt::Checked);
		else
			cbi->setCheckState(Qt::Unchecked);
	}

	QList<QComboBox*> combos = dialog->findChildren<QComboBox*>();
	foreach (QComboBox* combo, combos) {
		int defaultComboIndex = combo->property("guid_combo_default_index").toInt(&ok);
		if (ok && defaultComboIndex >= 0 && defaultComboIndex < combo->count())
			combo->setCurrentIndex(defaultComboIndex);
		else
			combo->setCurrentIndex(-1);
	}

	QList<QSlider*> scales = dialog->findChildren<QSlider*>();
	foreach (QSlider* scale, scales) {
		int defaultScaleValue = scale->property("guid_scale_default").toInt(&ok);
		if (ok && defaultScaleValue != INT_MIN)
			scale->setValue(defaultScaleValue);
		else
			scale->setValue(scale->minimum());
	}

	QList<QSpinBox*> spinBoxes = dialog->findChildren<QSpinBox*>();
	foreach (QSpinBox* spinBox, spinBoxes) {
		int defaultSpinBoxValue = spinBox->property("guid_spin_box_default").toInt(&ok);
		if (ok && defaultSpinBoxValue != INT_MIN)
			spinBox->setValue(defaultSpinBoxValue);
		else
			spinBox->setValue(spinBox->minimum());
	}

	QList<QDoubleSpinBox*> doubleSpinBoxes = dialog->findChildren<QDoubleSpinBox*>();
	foreach (QDoubleSpinBox* doubleSpinBox, doubleSpinBoxes) {
		double defaultDoubleSpinBoxValue = doubleSpinBox->property("guid_double_spin_box_default").toDouble(&ok);
		if (ok && defaultDoubleSpinBoxValue != -DBL_MAX)
			doubleSpinBox->setValue(defaultDoubleSpinBoxValue);
		else
			doubleSpinBox->setValue(doubleSpinBox->minimum());
	}

	QList<QTreeWidget*> tw = dialog->findChildren<QTreeWidget*>();
	foreach (QTreeWidget* twi, tw) {
		twi->clearSelection();
	}

	// Run command
	if (!m_okCommand.isEmpty()) {
		QString command = m_okCommand;
		if (command.contains("GUID_VALUES_BASE64_URL")) {
			values = values.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
			command.replace("GUID_VALUES_BASE64_URL", values);
		} else if (command.contains("GUID_VALUES_BASE64")) {
			values = values.toUtf8().toBase64();
			command.replace("GUID_VALUES_BASE64", values);
		} else {
			command.replace("GUID_VALUES", values);
		}

		QStringList commandArgs = command.split("<>");

		QString commandExec = commandArgs.at(0);
		commandArgs.removeAt(0);
		QProcess* process = new QProcess;

		if (m_okCommandToFooter && footer) {
			connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [=]() {
				QString commandOutput = QString::fromLocal8Bit(process->readAllStandardOutput());
				updateFooterContent(footer, commandOutput.trimmed());

				delete process;
			});
			process->start(commandExec, commandArgs);
		} else {
			process->startDetached(commandExec, commandArgs);
		}
	}

	if (!m_okKeepOpen)
		exitGuid();
}

void Guid::printInteger(int v) {
	QOUT
	        qOut
	    << m_prefixOk + QString::number(v) << Qt::endl;
}

void Guid::quitDialog() {
	exitGuid(0);
}

void Guid::readStdIn() {
	QOUT_ERR
	QSocketNotifier* notifier = qobject_cast<QSocketNotifier*>(sender());
	QByteArray ba;
	bool isEnd = false;
	if (notifier) {
		if (!gs_stdin->isOpen())
			return;
		notifier->setEnabled(false);

		// HTML code can't be displayed correctly if it's incomplete.
		QTextEdit* te = m_type == TextInfo ? m_dialog->findChild<QTextEdit*>() : NULL;
		ba = readStdInLines(te && te->property("guid_html").toBool(), isEnd);
	}
	if (ba.isEmpty() && isEnd) {
		gs_stdin->close();
		//gs_stdin->deleteLater(); // hello segfault...
		//gs_stdin = NULL;
		notifier->deleteLater();
		return;
	}

	static QString cachedText;
	QString newText = QString::fromLocal8Bit(ba);
	if (newText.isEmpty() && cachedText.isEmpty()) {
		if (notifier)
			notifier->setEnabled(true);
		return;
	}

	QStringList input;
	if (m_type != TextInfo) {
		if (newText.endsWith('\n'))
			newText.resize(newText.length() - 1);
		input = newText.split('\n');
	}
	if (m_type == Progress) {
		QProgressDialog* dlg = static_cast<QProgressDialog*>(m_dialog);

		const int oldValue = dlg->value();
		bool ok;
		foreach (QString line, input) {
			if (line.startsWith('#')) {
				dlg->setLabelText(labelText(line.mid(1)));
			} else {
				static const QRegularExpression nondigit("[^0-9]");
				int u = line.section(nondigit, 0, 0).toInt(&ok);
				if (ok)
					dlg->setValue(qMin(100, u));
			}
		}

		if (dlg->maximum() == 0) {
			// we just need the label support
			if (notifier)
				notifier->setEnabled(true);
			return;
		}

		if (dlg->value() == 100) {
			finishProgress();
		} else if (oldValue == 100) {
			disconnect(dlg, SIGNAL(canceled()), dlg, SLOT(accept()));
			connect(dlg, SIGNAL(canceled()), dlg, SLOT(reject()));
			dlg->setCancelButtonText(m_cancel.isNull() ? tr("Cancel") : m_cancel);
		} else if (dlg->property("guid_eta").toBool()) {
			static QDateTime starttime;
			if (starttime.isNull()) {
				starttime = QDateTime::currentDateTime();
			} else if (dlg->value() > 0) {
				const qint64 secs = starttime.secsTo(QDateTime::currentDateTime());
				QString eta = QTime(0, 0, 0).addSecs(100 * secs / dlg->value() - secs).toString();
				foreach (QWidget* w, dlg->findChildren<QWidget*>())
					w->setToolTip(eta);
			}
		}
	} else if (m_type == TextInfo) {
		if (QTextEdit* te = m_dialog->findChild<QTextEdit*>()) {
			cachedText += newText;
			static QPropertyAnimation* animator = NULL;
			if (!animator || animator->state() != QPropertyAnimation::Running) {
				const int oldValue = te->verticalScrollBar() ? te->verticalScrollBar()->value() : 0;
				if (te->property("guid_html").toBool())
					te->setHtml(te->toHtml() + cachedText);
				else
					te->setPlainText(te->toPlainText() + cachedText);
				cachedText.clear();
				if (te->verticalScrollBar() && te->property("guid_autoscroll").toBool()) {
					te->verticalScrollBar()->setValue(oldValue);
					if (!animator) {
						animator = new QPropertyAnimation(te->verticalScrollBar(), "value", this);
						animator->setEasingCurve(QEasingCurve::InOutCubic);
						connect(animator, SIGNAL(finished()), SLOT(readStdIn()));
					}
					const int diff = te->verticalScrollBar()->maximum() - oldValue;
					if (diff > 0) {
						animator->setDuration(qMin(qMax(200, diff), 2500));
						animator->setEndValue(te->verticalScrollBar()->maximum());
						animator->start();
					}
				}
			}
		}
	} else if (m_type == Notification) {
		bool userNeedsHelp = true;
		foreach (QString line, input) {
			int split = line.indexOf(':');
			if (split < 0)
				continue;
			if (line.left(split) == "icon") {
				userNeedsHelp = false;
				// TODO: some icon filename, seems gnome specific and i've no idea how to handle this atm.
				qOutErr << m_prefixErr + "'icon' command not yet supported - if you know what this is supposed to do, please file a bug" << Qt::endl;
			} else if (line.left(split) == "message" || line.left(split) == "tooltip") {
				userNeedsHelp = false;
				notify(line.mid(split + 1));
			} else if (line.left(split) == "visible") {
				userNeedsHelp = false;
				if (m_dialog)
					m_dialog->setVisible(line.mid(split + 1).trimmed().compare("false", Qt::CaseInsensitive) && line.mid(split + 1).trimmed().compare("0", Qt::CaseInsensitive));
				else
					qOutErr << m_prefixErr + "'visible' command only supported for failsafe dialog notification" << Qt::endl;
			} else if (line.left(split) == "hints") {
				m_notificationHints = line.mid(split + 1);
			}
		}
		if (userNeedsHelp)
			qOutErr << m_prefixErr + "icon: <filename>\nmessage: <UTF-8 encoded text>\ntooltip: <UTF-8 encoded text>\nvisible: <true|false>" << Qt::endl;
	} else if (m_type == List) {
		if (QTreeWidget* tw = m_dialog->findChild<QTreeWidget*>()) {
			const int twflags = tw->property("guid_list_flags").toInt();
			// Each line is the value of a single column.
			static int column = 0;
			foreach (QString value, input) {
				if (column == 0) {
					QStringList firstValue(value);
					addItems(tw, firstValue, twflags & 1, twflags & 1 << 1, twflags & 1 << 2);
				} else {
					tw->topLevelItem(tw->topLevelItemCount() - 1)->setText(column, value);
				}
				column = (column + 1) % tw->columnCount();
			}
		}
	}
	if (notifier)
		notifier->setEnabled(true);
}

void Guid::showDialog() {
	QDialog* dlg = static_cast<QDialog*>(m_dialog);
	if (dlg) {
		dlg->showNormal();
		setSysTrayAction("Show", false);
		setSysTrayAction("Minimize", true);
	}
}

void Guid::showSysTrayMenu(QSystemTrayIcon::ActivationReason reason) {
	if (reason == QSystemTrayIcon::Trigger) {
		QSystemTrayIcon* sysTrayIcon = static_cast<QSystemTrayIcon*>(m_sysTray);
		if (sysTrayIcon)
			sysTrayIcon->contextMenu()->popup(QCursor::pos());
	}
}

void Guid::toggleItems(QTreeWidgetItem* item, int column) {
	if (column)
		return; // not the checkmark

	static bool recursion = false;
	if (recursion)
		return;

	recursion = true;
	QTreeWidget* tw = item->treeWidget();
	for (int i = 0; i < tw->topLevelItemCount(); ++i) {
		QTreeWidgetItem* twi = tw->topLevelItem(i);
		if (twi != item)
			twi->setCheckState(0, Qt::Unchecked);
	}
	recursion = false;
}

void Guid::updateCombo(QString filePath) {
	// See the comment in "updateList()".
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	foreach (QComboBox* combo, watcher->parent()->findChildren<QComboBox*>()) {
		if (combo->property("guid_monitor_file").toBool() && combo->property("guid_file_path").toString() == filePath) {
			combo->clear();
			GList list = listValuesFromFile(filePath, true);
			combo->addItems(list.val);
			bool ok;
			int currentIndex = combo->property("guid_combo_default_index").toInt(&ok);
			if (ok && currentIndex > 0 && currentIndex < combo->count()) {
				combo->setCurrentIndex(currentIndex);
			}
		}
	}
}

void Guid::updateFooter(QString filePath) {
	if (!QFile::exists(filePath))
		return;

	QDialog* dlg = static_cast<QDialog*>(m_dialog);
	if (!dlg)
		return;

	QGroupBox* footer = dlg->findChild<QGroupBox*>("dialogFooter", Qt::FindDirectChildrenOnly);
	if (!footer)
		return;

	updateFooterContentFromFile(footer, filePath, true);
}

void Guid::updateList(QString filePath) {
	// The file containing list values has been updated. However, the way it was edited is not known.
	// Some editors delete the file (event "IN_DELETE_SELF") to replace it with new content, so the
	// watcher will stop monitoring the file. Here's the workaround: wait some time before testing if
	// the file exists, then add it again to the watcher.
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	foreach (QTreeWidget* tw, watcher->parent()->findChildren<QTreeWidget*>()) {
		bool propMonitorFile = tw->property("guid_monitor_file").toBool();
		QString propFilePath = tw->property("guid_file_path").toString();
		QString propSelectionType = tw->property("guid_list_selection_type").toString();
		QString propAddValue = tw->property("guid_list_add_value").toString();
		QString propFileSep = tw->property("guid_file_sep").toString();

		if (propMonitorFile && propFilePath == filePath) {
			int columnCount = tw->columnCount();
			Qt::ItemFlags flags = tw->topLevelItem(0)->flags();
			bool sortingEnabled = tw->isSortingEnabled();
			tw->setSortingEnabled(false);
			tw->clear();

			QString fileArg = "";
			if (!propAddValue.isEmpty())
				fileArg += "addValue=" + propAddValue + "@";
			if (!propFileSep.isEmpty())
				fileArg += "sep=" + propFileSep + "@";
			fileArg += filePath;
			GList list = listValuesFromFile(fileArg, true);
			list.val = addColumnToListValues(list.val, list.addValue, columnCount);
			for (int i = 0; i < list.val.count();) {
				QStringList itemValues;
				for (int j = 0; j < columnCount; ++j) {
					itemValues << list.val.at(i++);
					if (i == list.val.count())
						break;
				}
				QTreeWidgetItem* item = new QTreeWidgetItem(tw, itemValues);
				tw->addTopLevelItem(item);

				flags |= item->flags();
				item->setFlags(flags);
				item->setTextAlignment(0, Qt::AlignLeft);

				if (propSelectionType == "checklist") {
					QCheckBox* cb = new QCheckBox();
					cb->setContentsMargins(0, 0, 0, 0);
					if (itemValues.at(0).toLower() == "true")
						cb->setCheckState(Qt::Checked);
					else
						cb->setCheckState(Qt::Unchecked);
					cb->setStyleSheet("QCheckBox::indicator {subcontrol-position: center center;}");
					tw->setItemWidget(item, 0, cb);
				} else if (propSelectionType == "radiolist") {
					QRadioButton* rb = new QRadioButton();
					rb->setContentsMargins(0, 0, 0, 0);
					if (itemValues.at(0).toLower() == "true")
						rb->setChecked(true);
					else
						rb->setChecked(false);
					rb->setStyleSheet("QRadioButton::indicator {subcontrol-position: center center;}");
					tw->setItemWidget(item, 0, rb);
				}

				if (!propSelectionType.isEmpty())
					item->setText(0, QString());
			}

			for (int i = 0; i < columnCount; ++i) {
				tw->resizeColumnToContents(i);
			}

			tw->setSortingEnabled(sortingEnabled);
		}
	}
}

void Guid::updateLoadingIndicator(QString filePath) {
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	if (m_dialog)
		updateLoadingIndicatorContent(m_dialog, filePath, true);
}

void Guid::updateQRCode(QString filePath) {
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	foreach (QLabel* l, watcher->parent()->findChildren<QLabel*>()) {
		if (l->property("guid_qr_code_file_path").toString() == filePath)
			createQRCode(l, true);
	}
}

void Guid::updateText(QString filePath) {
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	foreach (QLabel* l, watcher->parent()->findChildren<QLabel*>()) {
		for (int i = 1; i < 10; ++i) {
			QString propMarkerFile = "guid_text_monitor_marker_file_" + QString::number(i);
			if (l->property(propMarkerFile.toStdString().c_str()).toString() == filePath) {
				setText(l, filePath);
			}
		}
	}
}

void Guid::updateTextInfo(QString filePath) {
	bool pathExists = pathTester(filePath);
	if (!pathExists)
		return;
	QFileSystemWatcher* watcher = static_cast<QFileSystemWatcher*>(sender());
	watcher->addPath(filePath);

	foreach (QTextEdit* ti, watcher->parent()->findChildren<QTextEdit*>()) {
		if (ti->property("guid_text_filename").toString() == filePath && ti->property("guid_text_monitor_file").toBool()) {
			setTextInfo(ti, true);
		}
	}
}

// End of "private slots"

/******************************************************************************
 * private (1 of 2): misc.
 ******************************************************************************/

void Guid::createQRCode(QLabel* label, bool waitIfEmpty) {
	QString text = label->property("guid_qr_code_text").toString();
	QString filePath = label->property("guid_qr_code_file_path").toString();
	if (QFile::exists(filePath)) {
		text = getFileContent(filePath, waitIfEmpty);

		int line = label->property("guid_qr_code_line").toInt();
		if (line > 0)
			text = text.section('\n', line - 1, line - 1).remove('\r');

		int col = label->property("guid_qr_code_col").toInt();
		QString colSep = label->property("guid_qr_code_col_sep").toString();
		if (col > 0 && !colSep.isEmpty())
			text = text.section(colSep, col - 1, col - 1);
	}

	QString errCorrLevel = label->property("guid_qr_code_err_corr_level").toString();
	qrcodegen::QrCode::Ecc ecc = qrcodegen::QrCode::Ecc::HIGH;
	if (errCorrLevel == "low")
		ecc = qrcodegen::QrCode::Ecc::LOW;
	else if (errCorrLevel == "medium")
		ecc = qrcodegen::QrCode::Ecc::MEDIUM;
	else if (errCorrLevel == "quartile")
		ecc = qrcodegen::QrCode::Ecc::QUARTILE;

	try {
		qrcodegen::QrCode qrCode = qrcodegen::QrCode::encodeText(text.toUtf8().data(), ecc);
		qint32 qrCodeSize = qrCode.getSize();
		QImage qrCodeImage(qrCodeSize, qrCodeSize, QImage::Format_RGB32);
		QRgb colorBlack = qRgb(0, 0, 0);
		QRgb colorWhite = qRgb(255, 255, 255);
		for (int y = 0; y < qrCodeSize; ++y) {
			for (int x = 0; x < qrCodeSize; ++x) {
				qrCodeImage.setPixel(x, y, qrCode.getModule(x, y) ? colorBlack : colorWhite);
			}
		}
		int size = label->property("guid_qr_code_size").toInt();
		int imageSize = (size > 0) ? size : 256;
		label->setPixmap(QPixmap::fromImage(qrCodeImage.scaled(imageSize, imageSize, Qt::KeepAspectRatio, Qt::FastTransformation), Qt::MonoOnly));
	} catch (const qrcodegen::data_too_long&) {
		QOUT_ERR
		qOutErr << m_prefixErr + "the text is too long to generate a QR code" << Qt::endl;
		label->setPixmap(QPixmap());
	}
}

bool Guid::error(const QString message) {
	QOUT_ERR
	qOutErr << m_prefixErr + message << Qt::endl;
	QMetaObject::invokeMethod(this, "exitGuid", Qt::QueuedConnection, Q_ARG(int, 3));
	return true;
}

QString Guid::labelText(const QString& s) const {
	// zenity uses pango markup, https://developer.gnome.org/pygtk/stable/pango-markup-language.html
	// This near-html-subset isn't really compatible w/ Qt's html subset and we end up
	// w/ a weird mix of ASCII escape codes and html tags
	// the below is NOT a perfect translation

	// known "caveats"
	// pango termiantes the string for "\0" (we do not - atm)
	// pango inserts some control char for "\f", but that's not reasonably handled by gtk label (so it's ignored here)
	if (m_zenity) {
		QString r = s;
		// First replace backslashes with alarms to avoid false positives below.
		// The alarm is treated as invalid and not supported by zenity/pango either
		r.replace("\\\\", "\a")
		    .replace("\\n", "<br>")
		    .replace("\\t", "&nbsp;&nbsp;&nbsp;")
		    .replace("\\r", "<br>");
		int idx = 0;
		while (true) {
			static const QRegularExpression octet("\\\\([0-9]{1,3})");
			idx = r.indexOf(octet, idx);
			if (idx < 0)
				break;
			int sz = 0;
			while (sz < 3 && r.at(idx + sz + 1).isDigit())
				++sz;
			r.replace(idx, sz + 1, QChar(r.midRef(idx + 1, sz).toUInt(nullptr, 8)));
		}
		r.remove("\\").replace(("\a"), "\\");
		return r;
	}
	return s;
}

void Guid::listenToStdIn() {
	if (gs_stdin)
		return;
	gs_stdin = new QFile;
	if (gs_stdin->open(stdin, QIODevice::ReadOnly)) {
		QSocketNotifier* snr = new QSocketNotifier(gs_stdin->handle(), QSocketNotifier::Read, gs_stdin);
		connect(snr, SIGNAL(activated(int)), SLOT(readStdIn()));
	} else {
		delete gs_stdin;
		gs_stdin = NULL;
	}
}

void Guid::notify(const QString message, bool noClose) {
	if (QDBusConnection::sessionBus().interface()->isServiceRegistered("org.freedesktop.Notifications")) {
		QDBusInterface notifications("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications");
		const QString summary = (message.length() < 32) ? message : message.left(25) + "...";
		QVariantMap hintMap;
		QStringList hintList = m_notificationHints.split(':');
		for (int i = 0; i < hintList.count() - 1; i += 2)
			hintMap.insert(hintList.at(i), hintList.at(i + 1));
		QDBusMessage msg = notifications.call("Notify", "Guid", m_notificationId, "dialog-information", summary, message,
		    QStringList() /*actions*/, hintMap, m_timeout);
		if (msg.arguments().count())
			m_notificationId = msg.arguments().at(0).toUInt();
		return;
	}

	QMessageBox* dlg = static_cast<QMessageBox*>(m_dialog);
	if (!dlg) {
		dlg = new QMessageBox;
		dlg->setIcon(QMessageBox::Information);
		dlg->setStandardButtons(noClose ? QMessageBox::NoButton : QMessageBox::Ok);
		dlg->setWindowFlags(Qt::ToolTip);
		dlg->setWindowOpacity(0.8);
		if (QLabel* l = dlg->findChild<QLabel*>("qt_msgbox_label")) {
			l->setWordWrap(true);
			if (m_selectableLabel)
				l->setTextInteractionFlags(l->textInteractionFlags() | Qt::TextSelectableByMouse);
		}
	}
	dlg->setText(labelText(message));
	SHOW_DIALOG
	dlg->adjustSize();
	dlg->move(QGuiApplication::screens().at(0)->availableGeometry().topRight() - QPoint(dlg->width() + 20, -20));
}

void Guid::notifyWhenReady() {
	QOUT_ERR
	QFile file(m_notifyFile);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write("ready\n");
		file.close();
	} else {
		qOutErr << m_prefixErr + "unable to write to the file" << m_notifyFile << Qt::endl;
	}
}

QString Guid::printForms() {
	QOUT_ERR
	QOUT QFileDialog* dialog = static_cast<QFileDialog*>(m_dialog);
	QFormLayout* fl = dialog->findChild<QFormLayout*>("dialogFormLayout");
	QStringList resultList;
	ValuePair resultPair;
	QString dateFormat = dialog->property("guid_date_format").toString();
	QString separator = dialog->property("guid_separator").toString();
	QString listColumnSeparator = dialog->property("guid_list_column_separator").toString();
	QString listRowSeparator = dialog->property("guid_list_row_separator").toString();
	for (int i = 0; i < fl->count(); ++i) {
		if (QLayoutItem* li = fl->itemAt(i, QFormLayout::FieldRole)) {
			resultPair = getFormsWidgetValue(li->widget(), dateFormat, separator, listColumnSeparator, listRowSeparator);
			if (resultPair.first)
				resultList << resultPair.second;
		}
	}

	// The output can't be parsed reliably if a value contains the separator.
	QStringList values;
	foreach (QLineEdit* entry, dialog->findChildren<QLineEdit*>()) {
		if (!entry->parent()->property("guid_file_sel_container").toBool())
			values << entry->text();
	}
	foreach (QTextEdit* textEntry, dialog->findChildren<QTextEdit*>()) {
		if (!textEntry->isReadOnly()) {
			QString value = textEntry->toPlainText();
			QString nsep = textEntry->property("guid_text_info_nsep").toString();
			if (!nsep.isEmpty())
				value.replace("\n", nsep);
			values << value;
		}
	}
	foreach (QComboBox* combo, dialog->findChildren<QComboBox*>())
		values << combo->currentText();
	if (!separator.isEmpty() && !values.filter(separator).isEmpty())
		qOutErr << m_prefixErr + "a value contains the output separator. Another one can be set with --separator." << Qt::endl;

	QString result = m_prefixOk + resultList.join(separator);
	qOut << result << Qt::endl;
	return result;
}

bool Guid::readGeneral(QStringList& args) {
	QStringList remains;
	const bool isForms = args.contains("--forms");
	bool isFormsWidget = false;
	for (int i = 0; i < args.count(); ++i) {
		// In forms, "--font-family" and "--font-size" added after a widget only apply to this widget.
		if (isForms && (args.at(i) == "--text" || args.at(i).startsWith("--add-")))
			isFormsWidget = true;

		if (args.at(i) == "--title") {
			m_caption = NEXT_ARG;
		} else if (args.at(i) == "--window-icon") {
			m_icon = NEXT_ARG;
		} else if (args.at(i) == "--width") {
			bool ok;
			const int w = getDialogLength(NEXT_ARG, getScreenSize().width(), &ok);
			if (!ok)
				return !error("--width must be followed by a positive number or percentage");
			m_size.setWidth(w);
		} else if (args.at(i) == "--height") {
			bool ok;
			const int h = getDialogLength(NEXT_ARG, getScreenSize().height(), &ok);
			if (!ok)
				return !error("--height must be followed by a positive number or percentage");
			m_size.setHeight(h);
		} else if (args.at(i) == "--padding") {
			bool ok;
			const int p = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--padding must be followed by a positive number");
			m_padding = p;
		} else if (args.at(i) == "--spacing") {
			bool ok;
			const int s = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--spacing must be followed by a positive number");
			m_spacing = s;
		} else if (args.at(i) == "--font-family" && !isFormsWidget) {
			m_fontFamily = NEXT_ARG;
		} else if (args.at(i) == "--font-size" && !isFormsWidget) {
			bool ok;
			m_fontSize = NEXT_ARG.toDouble(&ok);
			if (!ok || m_fontSize <= 0)
				return !error("--font-size must be followed by a positive number");
		} else if (args.at(i) == "--colors") {
			QStringList colors = NEXT_ARG.split('|');
			if (colors.count() != 2 || !QColor(colors.at(0)).isValid() || !QColor(colors.at(1)).isValid())
				return !error("--colors must be followed by the primary color and the secondary color separated with \"|\"");
			m_colorPrimary = QColor(colors.at(0)).name();
			m_colorSecondary = QColor(colors.at(1)).name();
		} else if (args.at(i) == "--font-antialias") {
			m_fontAntialias = NEXT_ARG;
			if (!QStringList({ "prefer", "no", "no-subpixel" }).contains(m_fontAntialias))
				return !error("--font-antialias must be followed by \"prefer\", \"no\" or \"no-subpixel\"");
		} else if (args.at(i) == "--font-hinting") {
			m_fontHinting = NEXT_ARG;
			if (!QStringList({ "default", "full", "no", "vertical" }).contains(m_fontHinting))
				return !error("--font-hinting must be followed by \"default\", \"full\", \"no\" or \"vertical\"");
		} else if (args.at(i) == "--timeout") {
			bool ok;
			const int t = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--timeout must be followed by a positive number");
			m_hasTimeout = true;
			QTimer::singleShot(t * 1000, this, SLOT(quitDialog()));
		} else if (args.at(i) == "--ok-label") {
			m_ok = NEXT_ARG;
		} else if (args.at(i) == "--cancel-label") {
			m_cancel = NEXT_ARG;
		} else if (args.at(i) == "--modal") {
			m_modal = true;
		} else if (args.at(i) == "--always-on-top") {
			m_alwaysOnTop = true;
		} else if (args.at(i) == "--no-focus") {
			m_noFocus = true;
		} else if (args.at(i) == "--no-taskbar") {
			m_noTaskbar = true;
		} else if (args.at(i) == "--notify-when-ready") {
			m_notifyFile = NEXT_ARG;
		} else if (args.at(i) == "--attach") {
			bool ok;
			const int w = NEXT_ARG.toUInt(&ok, 0);
			if (!ok)
				return !error("--attach must be followed by a positive number");
			m_parentWindow = w;
		} else if (args.at(i) == "--output-prefix-ok") {
			m_prefixOk = NEXT_ARG;
		} else if (args.at(i) == "--output-prefix-err") {
			m_prefixErr = NEXT_ARG;
		} else {
			remains << args.at(i);
		}
	}
	args = remains;
	return true;
}

void Guid::setColors() {
	QPalette palette = QApplication::palette();
	palette.setColor(QPalette::Highlight, QColor(m_colorPrimary));
	palette.setColor(QPalette::HighlightedText, Qt::white);
	QApplication::setPalette(palette);

	QString style = QString(
	    "QPushButton {border: 1px solid %1; background-color: %2;}"
	    "QPushButton:hover:enabled {background-color: %1; color: #ffffff;}"
	    "QLineEdit:focus, QTextEdit:focus {border: 1px solid %1;}"
	    "QMenuBar::item:selected, QMenu::item:selected {color: #000000; background-color: %2;}"
	    "QTabBar::tab:hover:!selected {background-color: %2;}"
	    "QTreeView::item:selected {color: #ffffff; background-color: %1;}"
	    "QTreeView::item:hover:!selected {background-color: %2;}");
	setStyleSheet(style.arg(m_colorPrimary, m_colorSecondary));
}

void Guid::setSysTrayAction(QString actionId, bool valueToSet) {
	QSystemTrayIcon* sysTrayIcon = static_cast<QSystemTrayIcon*>(m_sysTray);
	if (sysTrayIcon) {
		QList<QAction*> actions = sysTrayIcon->contextMenu()->actions();
		foreach (QAction* action, actions) {
			if (action->property("guid_systray_menu_action").toString() == actionId) {
				action->setEnabled(valueToSet);
				break;
			}
		}
	}
}

void Guid::updateLoadingIndicatorContent(QDialog* dlg, QString filePath, bool waitIfEmpty) {
	QLabel* loadingIndicator = dlg->findChild<QLabel*>("dialogLoadingIndicator");
	QLabel* loadingIndicatorText = dlg->findChild<QLabel*>("dialogLoadingIndicatorText");
	if (!loadingIndicator || !loadingIndicatorText)
		return;

	QString content = getFileContent(filePath, waitIfEmpty).trimmed();
	bool isLoading = content.section(':', 0, 0) == "true";

	if (isLoading) {
		if (!loadingIndicator->movie()) {
			QMovie* movie = new QMovie(":/loading-indicator", QByteArray(), loadingIndicator);
			movie->setScaledSize(QSize(32, 32));
			loadingIndicator->setMovie(movie);
		}
		loadingIndicator->movie()->start();
		loadingIndicatorText->setText(content.contains(':') ? content.section(':', 1) : tr("Waiting..."));
	} else if (loadingIndicator->movie()) {
		loadingIndicator->movie()->stop();
	}

	loadingIndicator->setVisible(isLoading);
	loadingIndicatorText->setVisible(isLoading);
}

void Guid::updateOkButton(QDialog* dlg, QWidget* tab) {
	QDialogButtonBox* btns = dlg->findChild<QDialogButtonBox*>();
	QPushButton* okButton = btns ? btns->button(QDialogButtonBox::Ok) : NULL;
	if (!okButton)
		return;

	QString defaultName = okButton->property("guid_ok_button_default_name").toString();
	if (defaultName.isEmpty()) {
		defaultName = m_ok.isNull() ? okButton->text() : m_ok;
		okButton->setProperty("guid_ok_button_default_name", defaultName);
	}

	QString tabButtonName = tab->property("guid_tab_ok_button_name").toString();
	okButton->setText(tabButtonName.isEmpty() ? defaultName : tabButtonName);
	okButton->setEnabled(!tab->property("guid_tab_disable_buttons").toBool());
}

void Guid::updateFooterContent(QGroupBox* footer, QString newEntry) {
	if (!footer)
		return;

	QFormLayout* footerLayout = static_cast<QFormLayout*>(footer->layout());
	if (!footerLayout)
		return;

	int nbEntriesToDisplay = footer->property("guid_footer_nb_entries").toInt();
	int footerHeight = footer->height();
	footer->setVisible(true);

	QLabel* newLabel = new QLabel();
	newLabel->setText(newEntry);
	newLabel->setWordWrap(true);
	newLabel->setTextInteractionFlags(newLabel->textInteractionFlags() | Qt::TextSelectableByMouse);

	footerLayout->insertRow(0, newLabel);

	int nbEntries = 0;
	for (int i = 0; i < footerLayout->count(); ++i) {
		nbEntries++;
		if (nbEntries <= nbEntriesToDisplay)
			continue;
		footerLayout->removeRow(nbEntries - 1);
	}

	int newFooterHeight = footer->height();
	if (newFooterHeight > footerHeight) {
		QFileDialog* dialog = static_cast<QFileDialog*>(m_dialog);
		if (dialog) {
			QSize dialogSize = dialog->size();
			dialogSize.setHeight(newFooterHeight - footerHeight);
			dialog->resize(dialogSize);
		}
	}
}

void Guid::updateFooterContentFromFile(QGroupBox* footer, QString filePath, bool waitIfEmpty) {
	if (!QFile::exists(filePath))
		return;

	QStringList newEntries = getFileContent(filePath, waitIfEmpty).trimmed().replace(QRegExp("[\r\n]+"), "\n").split("\n");

	int nbNewEntries = newEntries.count();
	for (int i = nbNewEntries - 1; i >= 0; --i) {
		updateFooterContent(footer, newEntries.at(i));
	}
}

// End of "private (1 of 2): misc."

/******************************************************************************
 * private (2 of 2): show dialogs
 ******************************************************************************/

char Guid::showCalendar(const QStringList& args) {
	QOUT_ERR
	NEW_DIALOG

	QDate date = QDate::currentDate();
	int d, m, y;
	date.getDate(&y, &m, &d);
	QLabel* label = new QLabel("");
	bool ok;
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text") {
			label = new QLabel(NEXT_ARG, dlg);
			tll->addWidget(label);
		} else if (args.at(i) == "--align") {
			if (label) {
				QString alignment = NEXT_ARG;
				if (alignment == "left")
					label->setAlignment(Qt::AlignLeft);
				else if (alignment == "center")
					label->setAlignment(Qt::AlignCenter);
				else if (alignment == "right")
					label->setAlignment(Qt::AlignRight);
				else
					qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
			} else
				WARN_UNKNOWN_ARG("--text");
		} else if (args.at(i) == "--day") {
			d = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--day must be followed by a positive number");
		} else if (args.at(i) == "--month") {
			m = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--month must be followed by a positive number");
		} else if (args.at(i) == "--year") {
			y = NEXT_ARG.toUInt(&ok);
			if (!ok)
				return !error("--year must be followed by a positive number");
		} else if (args.at(i) == "--date-format") {
			dlg->setProperty("guid_date_format", NEXT_ARG);
		} else {
			WARN_UNKNOWN_ARG("--calendar")
		}
	}
	date.setDate(y, m, d);

	QCalendarWidget* cal = new QCalendarWidget(dlg);
	cal->setSelectedDate(date);
	tll->addWidget(cal);
	connect(cal, SIGNAL(activated(const QDate&)), dlg, SLOT(accept()));

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	SHOW_DIALOG
	return 0;
}

char Guid::showColorSelection(const QStringList& args) {
	QOUT_ERR
	QColorDialog* dlg = new QColorDialog;

	if (!m_caption.isNull())
		dlg->setWindowTitle(m_caption);

	QVariantList l = QSettings("guid").value("CustomPalette").toList();
	for (int i = 0; i < l.count() && i < dlg->customCount(); ++i)
		dlg->setCustomColor(i, QColor(l.at(i).toUInt()));
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--color") {
			dlg->setCurrentColor(QColor(NEXT_ARG));
		} else if (args.at(i) == "--show-palette") {
			qOutErr << m_prefixErr + "The show-palette parameter is not supported by guid. Sorry." << Qt::endl;
			void(0);
		} else if (args.at(i) == "--custom-palette") {
			if (i + 1 < args.count()) {
				QString path = NEXT_ARG;
				QFile file(path);
				if (file.open(QIODevice::ReadOnly)) {
					QStringList pal = QString::fromLocal8Bit(file.readAll()).split('\n');
					int r, g, b;
					bool ok;
					int idx = 0;
					for (const QString& line : pal) {
						if (idx > 47)
							break; // sorry :(
						QStringList color = line.split(QRegularExpression("\\s+"), SKIP_EMPTY);
						if (color.count() < 3)
							continue;
						r = color.at(0).toInt(&ok);
						if (!ok)
							continue;
						g = color.at(1).toInt(&ok);
						if (!ok)
							continue;
						b = color.at(2).toInt(&ok);
						if (!ok)
							continue;
						dlg->setStandardColor(idx++, QColor(r, g, b));
					}
					while (idx < 48) {
						dlg->setStandardColor(idx++, Qt::black);
					}
					file.close();
				} else {
					qOutErr << m_prefixErr + "Cannot read" << path.toLocal8Bit().constData() << Qt::endl;
				}
			} else {
				qOutErr << m_prefixErr + "You have to provide a gimp palette (*.gpl)" << Qt::endl;
			}
		} else {
			WARN_UNKNOWN_ARG("--color-selection")
		}
	}
	SHOW_DIALOG
	return 0;
}

char Guid::showEntry(const QStringList& args) {
	QInputDialog* dlg = new QInputDialog;
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text")
			dlg->setLabelText(labelText(NEXT_ARG));
		else if (args.at(i) == "--entry-text")
			dlg->setTextValue(NEXT_ARG);
		else if (args.at(i) == "--hide-text")
			dlg->setTextEchoMode(QLineEdit::Password);
		else if (args.at(i) == "--values") {
			dlg->setComboBoxItems(NEXT_ARG.split('|'));
			dlg->setComboBoxEditable(true);
		} else if (args.at(i) == "--int") {
			dlg->setInputMode(QInputDialog::IntInput);
			dlg->setIntRange(INT_MIN, INT_MAX);
			dlg->setIntValue(NEXT_ARG.toInt());
		} else if (args.at(i) == "--float") {
			dlg->setInputMode(QInputDialog::DoubleInput);
			dlg->setDoubleRange(-DBL_MAX, DBL_MAX);
			dlg->setDoubleValue(NEXT_ARG.toDouble());
		} else {
			WARN_UNKNOWN_ARG("--entry")
		}
	}
	SHOW_DIALOG

	// The combo box is only created when the dialog is shown. See also "--editable" in forms.
	QComboBox* combo = dlg->findChild<QComboBox*>();
	if (combo && combo->completer())
		combo->completer()->setCaseSensitivity(Qt::CaseSensitive);

	return 0;
}

char Guid::showFileSelection(const QStringList& args) {
	QFileDialog* dlg = new QFileDialog;
	QSettings settings("guid");
	dlg->setViewMode(settings.value("FileDetails", false).toBool() ? QFileDialog::Detail : QFileDialog::List);
	dlg->setFileMode(QFileDialog::ExistingFile);
	dlg->setOption(QFileDialog::DontConfirmOverwrite, false);
	dlg->setProperty("guid_separator", "|");
	QVariantList l = settings.value("Bookmarks").toList();
	QList<QUrl> bookmarks;
	for (int i = 0; i < l.count(); ++i)
		bookmarks << l.at(i).toUrl();
	if (!bookmarks.isEmpty())
		dlg->setSidebarUrls(bookmarks);
	QStringList mimeFilters;
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--filename") {
			QString path = NEXT_ARG;
			if (path.endsWith("/."))
				dlg->setDirectory(path);
			else
				dlg->selectFile(path);
		} else if (args.at(i) == "--multiple")
			dlg->setFileMode(QFileDialog::ExistingFiles);
		else if (args.at(i) == "--directory") {
			dlg->setFileMode(QFileDialog::Directory);
			dlg->setOption(QFileDialog::ShowDirsOnly);
		} else if (args.at(i) == "--save") {
			dlg->setFileMode(QFileDialog::AnyFile);
			dlg->setAcceptMode(QFileDialog::AcceptSave);
		} else if (args.at(i) == "--separator")
			dlg->setProperty("guid_separator", NEXT_ARG);
		else if (args.at(i) == "--confirm-overwrite")
			dlg->setOption(QFileDialog::DontConfirmOverwrite, false);
		else if (args.at(i) == "--file-filter") {
			QString mimeFilter = NEXT_ARG;
			const int idx = mimeFilter.indexOf('|');
			if (idx > -1)
				mimeFilter = mimeFilter.left(idx).trimmed() + " (" + mimeFilter.mid(idx + 1).trimmed() + ")";
			mimeFilters << mimeFilter;
		} else {
			WARN_UNKNOWN_ARG("--file-selection")
		}
	}
	dlg->setNameFilters(mimeFilters);
	SHOW_DIALOG
	return 0;
}

char Guid::showFontSelection(const QStringList& args) {
	QOUT_ERR
	QFontDialog* dlg = new QFontDialog;
	QString pattern = "%1-%2:%3:%4";
	QString sample = "The quick brown fox jumps over the lazy dog.";
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--type") {
			QStringList types = NEXT_ARG.split(',');
			QFontDialog::FontDialogOptions opts;
			for (const QString& type : types) {
				if (type == "vector")
					opts |= QFontDialog::ScalableFonts;
				if (type == "bitmap")
					opts |= QFontDialog::NonScalableFonts;
				if (type == "fixed")
					opts |= QFontDialog::MonospacedFonts;
				if (type == "variable")
					opts |= QFontDialog::ProportionalFonts;
			}
			if (opts) // https://bugreports.qt.io/browse/QTBUG-93473
				dlg->setOptions(opts);
			dlg->setCurrentFont(QFont()); // also works around the bug :P
		} else if (args.at(i) == "--pattern") {
			pattern = NEXT_ARG;
			if (!pattern.contains("%1"))
				qOutErr << m_prefixErr + "The output pattern doesn't include a placeholder for the font name..." << Qt::endl;
		} else if (args.at(i) == "--sample") {
			sample = NEXT_ARG;
		} else {
			WARN_UNKNOWN_ARG("--font-selection")
		}
	}
	if (QLineEdit* smpl = dlg->findChild<QLineEdit*>("qt_fontDialog_sampleEdit"))
		smpl->setText(sample);
	dlg->setProperty("guid_fontpattern", pattern);
	SHOW_DIALOG
	return 0;
}

char Guid::showForms(const QStringList& args) {
	QOUT_ERR
	QSettings guidQSsettings("guid");

	/**************************************
     * Container: Dialog: QDialog *dlg
     **************************************/

	NEW_DIALOG // *dlg, *tll

	    dlg->setProperty("guid_separator", "|");
	dlg->setProperty("guid_list_column_separator", ",");
	dlg->setProperty("guid_list_row_separator", "~");

	Qt::WindowFlags dlgFlags = Qt::WindowCloseButtonHint;
	dlg->setWindowFlags(dlgFlags);

	const int wPadding = (m_padding >= 0) ? m_padding : 12; // Form padding
	const int wSpacing = (m_spacing >= 0) ? m_spacing : 12; // Form widget vertical spacing
	const int wMargin = 12; // Header, group and footer margins, and form widget horizontal spacing

	bool noCancelButton = false;

	QString sysTrayIconPath = "";

	FormsSettings formsSettings;

	/**************************************
     * Container: Top-level layout: QVBoxLayout *tll
     **************************************/

	tll->setContentsMargins(0, 0, 0, 0);
	tll->setSpacing(0);

	// 1. Form label

	QLabel* formLabel = new QLabel(dlg);
	formLabel->setVisible(false);
	// Qt ignores margins when they don't fit in the initial size of the label.
	formLabel->resize(3 * wPadding, 3 * wPadding);
	formLabel->setContentsMargins(wPadding, wPadding, wPadding, 0);

	bool formLabelInBold = true;

	tll->addWidget(formLabel);

	// 2. Top menu layout

	QFormLayout* tml = new QFormLayout();
	tml->setContentsMargins(0, 0, 0, 0);
	tml->setHorizontalSpacing(wMargin);
	tml->setVerticalSpacing(wSpacing);

	tll->addLayout(tml);

	// 3. Header

	QWidget* header = new QWidget();
	header->setVisible(false);
	header->setContentsMargins(0, 0, 0, 0);
	header->setProperty("guid_header_container", true);

	QFormLayout* headerLayout = new QFormLayout();
	headerLayout->setContentsMargins(wPadding, wMargin, wPadding, wMargin);
	headerLayout->setHorizontalSpacing(wMargin);
	headerLayout->setVerticalSpacing(wSpacing);

	header->setLayout(headerLayout);

	QLabel* headerLabel = NULL;
	bool addingToHeader = false;

	tll->addWidget(header);

	// 4. Form layout

	QFormLayout* fl = new QFormLayout();
	fl->setObjectName("dialogFormLayout");
	fl->setContentsMargins(wPadding, wPadding, wPadding, wPadding);
	fl->setHorizontalSpacing(wMargin);
	fl->setVerticalSpacing(wSpacing);

	tll->addLayout(fl);

	// 5. Footer

	QFormLayout* footerContainerLayout = new QFormLayout();
	footerContainerLayout->setContentsMargins(wPadding, 0, wPadding, wPadding);
	footerContainerLayout->setHorizontalSpacing(wMargin);
	footerContainerLayout->setVerticalSpacing(wSpacing);

	QGroupBox* footer = new QGroupBox(tr("Recent activity"));
	footer->setObjectName("dialogFooter");
	footer->setProperty("guid_footer_nb_entries", 3);
	footer->setProperty("guid_footer_file_path", "");
	footer->setProperty("guid_footer_monitor_file", false);
	footer->setVisible(false);

	QFileSystemWatcher* footerWatcher = new QFileSystemWatcher(dlg);

	QFormLayout* footerLayout = new QFormLayout();
	footerLayout->setContentsMargins(wMargin, wMargin, wMargin, wMargin);
	footerLayout->setHorizontalSpacing(wMargin);
	footerLayout->setVerticalSpacing(wSpacing);
	footer->setLayout(footerLayout);

	footerContainerLayout->addRow(footer);
	tll->addLayout(footerContainerLayout);

	// 6. Stretch

	tll->addStretch();

	// 7. Status bar (added to the top-level layout under dialog buttons)

	QWidget* statusBar = NULL;
	QFormLayout* statusBarLayout = NULL;
	bool addingToStatusBar = false;

	// 8. Loading indicator (added near dialog buttons)

	QFileSystemWatcher* loadingIndicatorWatcher = NULL;

	/**************************************
     * Container: Group
     **************************************/

	QGroupBox* lastGroup = NULL;
	QLabel* lastGroupLabel = NULL;
	QFormLayout* lastGroupLayout = NULL;
	QString lastGroupName = "";

	/**************************************
     * Container: Tabs
     **************************************/

	QTabWidget* lastTabBar = new QTabWidget();
	lastTabBar->setProperty("guid_tab_bar_verbose", false);
	lastTabBar->setStyleSheet(QTABBAR_STYLE);

	QLabel* lastTabBarLabel = NULL;
	QFormLayout* lastTabLayout = NULL;
	QWidget* lastTab = NULL;
	QString lastTabName = "";
	int lastTabIndex = -1;

	/**************************************
     * Container: Columns
     **************************************/

	QString lastColumn = NULL;
	bool hideCol1Label = false;

	QWidget* columnsContainer = NULL;
	QHBoxLayout* columnsLayout = NULL;

	// Column 1
	Qt::AlignmentFlag col1VAlignFlag = Qt::AlignTop;
	QString col1HSpacer = "";
	QLabel* labelCol1 = NULL;

	// Column 2
	Qt::AlignmentFlag col2VAlignFlag = Qt::AlignTop;
	QString col2HSpacer = "";

	/**************************************
     * Widgets
     **************************************/

	QWidget* lastWidget = NULL;
	QString lastWidgetId = NULL;
	QString lastWidgetVar = "";

	// calendar
	QCalendarWidget* lastCalendar = NULL;
	QLabel* lastCalendarLabel = NULL;

	// checkbox
	QCheckBox* lastCheckbox = NULL;
	QLabel* lastCheckboxLabel = NULL;

	// combo
	QComboBox* lastCombo = NULL;
	QLabel* lastComboLabel = NULL;
	GList lastComboGList = GList();
	QFileSystemWatcher* comboWatcher = new QFileSystemWatcher(dlg);

	// entry
	QLineEdit* lastEntry = NULL;
	QLabel* lastEntryLabel = NULL;

	// file-sel
	QFileDialog* lastFileSel = NULL;
	QLabel* lastFileSelLabel = NULL;
	QPushButton* lastFileSelButton = NULL;
	QLineEdit* lastFileSelEntry = NULL;
	QHBoxLayout* lastFileSelLayout = NULL;
	QWidget* lastFileSelContainer = NULL;

	// hrule
	QLabel* lastHRule = NULL;
	QLabel* lastHRuleLabel = NULL;
	QString lastHRuleCss = NULL;

	// list
	QTreeWidget* lastList = NULL;
	QLabel* lastListLabel = NULL;
	QWidget* lastListContainer = NULL;
	QFormLayout* lastListLayout = NULL;
	QPushButton* lastListButton = NULL;
	GList lastListGList = GList();
	bool lastListHeader = false;
	Qt::ItemFlags lastListFlags;
	int lastListHeight = -1;
	QStringList lastListColumns;
	QFileSystemWatcher* listWatcher = new QFileSystemWatcher(dlg);

	// menu
	QMenuBar* lastMenu = NULL;
	QLabel* lastMenuLabel = NULL;
	bool lastMenuIsTopMenu = false;

	// password
	QLineEdit* lastPassword = NULL;
	QLabel* lastPasswordLabel = NULL;

	// qr-code

	QLabel* lastQRCodeContainer = NULL;
	QLabel* lastQRCodeLabel = NULL;
	QFileSystemWatcher* qrCodeWatcher = new QFileSystemWatcher(dlg);

	// scale

	QSlider* lastScale = NULL;
	QLabel* lastScaleLabel = NULL;
	QLabel* lastScaleVal = NULL;

	QWidget* scaleContainer = NULL;
	QHBoxLayout* scaleHBoxLayout = NULL;

	// spin-box || double-spin-box
	QSpinBox* lastSpinBox = NULL;
	QLabel* lastSpinBoxLabel = NULL;
	QDoubleSpinBox* lastDoubleSpinBox = NULL;
	QLabel* lastDoubleSpinBoxLabel = NULL;

	// text
	QLabel* lastText = NULL;
	QLabel* lastTextLabel = NULL;
	QFileSystemWatcher* textWatcher = new QFileSystemWatcher(dlg);

	// text-info || text-browser

	QTextEdit* lastTextInfo = NULL;
	QLabel* lastTextInfoLabel = NULL;
	QTextBrowser* lastTextBrowser = NULL;
	QLabel* lastTextBrowserLabel = NULL;

	QFileSystemWatcher* textInfoWatcher = new QFileSystemWatcher(dlg);

	// vspacer
	QLabel* lastVSpacer = NULL;
	QLabel* lastVSpacerLabel = NULL;
	int lastVSpacerHeight = 0;

	/**************************************
     * Misc.
     **************************************/

	QString next_arg;
	QStringList next_arg_split;
	QStringList next_arg_join;
	WidgetSettings ws;
	bool ok;

	for (int i = 0; i < args.count(); ++i) {
		/********************************************************************************
         * WIDGET CONTAINERS
         ********************************************************************************/

		// --header
		if (args.at(i) == "--header") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (!ws.stop) {
				addingToHeader = true;
				addingToStatusBar = false;
				formsSettings.hasHeader = true;
				header->setVisible(true);

				if (!ws.hideLabel && !headerLabel) {
					headerLabel = new QLabel(next_arg);
					headerLayout->addRow(headerLabel);
				}

				QString hcCssRules;
				if (!ws.backgroundColor.isEmpty())
					hcCssRules += "background-color: " + ws.backgroundColor + ";";
				if (!ws.foregroundColor.isEmpty())
					hcCssRules += "color: " + ws.foregroundColor + ";";
				if (!hcCssRules.isEmpty())
					header->setStyleSheet(hcCssRules);
			} else {
				addingToHeader = false;
			}

			lastWidgetVar = "";
		}

		// --status-bar
		else if (args.at(i) == "--status-bar") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (!lastWidgetVar.isEmpty() && lastWidget) {
				lastWidget->setProperty("guid_var", lastWidgetVar);
			}

			if (!ws.stop) {
				addingToStatusBar = true;
				addingToHeader = false;

				if (!statusBar) {
					statusBar = new QWidget();
					statusBarLayout = new QFormLayout();
					statusBarLayout->setContentsMargins(wPadding, 3, wPadding, 3);
					statusBarLayout->setSpacing(3);
					statusBar->setLayout(statusBarLayout);

					if (!ws.hideLabel)
						statusBarLayout->addRow(new QLabel(next_arg));
				}

				QString sbCssRules;
				if (!ws.backgroundColor.isEmpty())
					sbCssRules += "background-color: " + ws.backgroundColor + ";";
				if (!ws.foregroundColor.isEmpty())
					sbCssRules += "color: " + ws.foregroundColor + ";";
				if (!sbCssRules.isEmpty())
					statusBar->setStyleSheet(sbCssRules);
			} else {
				addingToStatusBar = false;
			}

			lastWidgetVar.clear();
		}

		// --group
		else if (args.at(i) == "--group") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (!lastWidgetVar.isEmpty() && lastWidget) {
				lastWidget->setProperty("guid_var", lastWidgetVar);
			}

			if (ws.stop) {
				setGroup(lastGroup, fl, lastGroupLabel, lastGroupName);
			} else {
				lastGroupName = next_arg;
				lastGroup = new QGroupBox(lastGroupName);

				if (!ws.addLabel.isEmpty()) {
					lastGroupLabel = new QLabel(ws.addLabel);
				} else {
					lastGroupLabel = nullptr;
				}

				lastGroupLayout = new QFormLayout();
				lastGroupLayout->setContentsMargins(wMargin, wMargin, wMargin, wMargin);
				if (m_spacing >= 0)
					lastGroupLayout->setVerticalSpacing(m_spacing);
				lastGroup->setLayout(lastGroupLayout);
			}

			lastWidgetVar.clear();
		}

		// --tab
		else if (args.at(i) == "--tab") {
			if (!lastWidgetVar.isEmpty() && lastWidget) {
				lastWidget->setProperty("guid_var", lastWidgetVar);
			}
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (ws.stop) {
				setTabBar(lastTabBar, fl, lastTabBarLabel, lastTabName, lastTabIndex);
			} else if (lastTabName.isEmpty() || lastTabName != next_arg) {
				// The tab bar label can be set when adding the first tab.
				if (lastTabName.isEmpty() && !ws.addLabel.isEmpty()) {
					lastTabBarLabel = new QLabel(ws.addLabel);
				} else {
					lastTabBarLabel = nullptr;
				}

				lastTabIndex++;
				if (!next_arg.isEmpty())
					lastTabName = next_arg;
				else
					lastTabName = QString("Tab %1").arg(lastTabIndex);
				lastTab = new QWidget();
				lastTabLayout = new QFormLayout();
				if (m_spacing >= 0)
					lastTabLayout->setVerticalSpacing(m_spacing);

				lastTab->setLayout(lastTabLayout);
				lastTab->setProperty("guid_tab_disable_buttons", ws.disableButtons);
				lastTab->setProperty("guid_tab_ok_button_name", ws.okButtonName);

				if (ws.tabsToLeft && lastTabBar->tabPosition() != QTabWidget::West) {
					lastTabBar->setTabPosition(QTabWidget::West);
					lastTabBar->tabBar()->setStyle(new LeftTabBarStyle(qMax(0, ws.tabsToLeftVMargin)));
				}

				if (ws.verboseTabBar)
					lastTabBar->setProperty("guid_tab_bar_verbose", ws.verboseTabBar);

				int indexTab = lastTabBar->addTab(lastTab, lastTabName);
				if (ws.selected) {
					lastTabBar->setCurrentIndex(indexTab);
				}

				connect(lastTabBar, SIGNAL(currentChanged(int)), this, SLOT(afterTabBarClick(int)), Qt::UniqueConnection);
			}

			lastWidgetVar.clear();
		}

		// --col1
		else if (args.at(i) == "--col1") {
			if (!lastWidgetVar.isEmpty() && lastWidget) {
				lastWidget->setProperty("guid_var", lastWidgetVar);
			}
			lastColumn = "col1";
			columnsLayout = new QHBoxLayout();
			lastWidgetVar.clear();
		}

		// --col2
		else if (args.at(i) == "--col2") {
			if (!lastWidgetVar.isEmpty() && lastWidget) {
				lastWidget->setProperty("guid_var", lastWidgetVar);
			}
			lastColumn = "col2";
			lastWidgetVar.clear();
		}

		/********************************************************************************
         * WIDGETS
         ********************************************************************************/

		// QCalendarWidget: --add-calendar
		else if (args.at(i) == "--add-calendar") {
			SWITCH_FORM_WIDGET("calendar")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastCalendar = new QCalendarWidget(dlg);
			lastWidget = lastCalendar;
			lastCalendarLabel = new QLabel(next_arg);

			lastCalendar->setProperty("guid_hide", false);

			ADD_WIDGET_TO_FORM(lastCalendarLabel, lastCalendar)
		}

		// QCheckBox: --add-checkbox
		else if (args.at(i) == "--add-checkbox") {
			SWITCH_FORM_WIDGET("checkbox")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastCheckbox = new QCheckBox(next_arg, dlg);
			lastWidget = lastCheckbox;
			lastCheckboxLabel = new QLabel(ws.addLabel);

			QString lastCheckboxCss = "";
			if (ws.imageChecked.startsWith(":/") || QFile::exists(ws.imageChecked))
				lastCheckboxCss += "QCheckBox::indicator:checked {image: url(\"" + ws.imageChecked + "\");}";
			if (ws.imageUnchecked.startsWith(":/") || QFile::exists(ws.imageUnchecked))
				lastCheckboxCss += "QCheckBox::indicator:unchecked {image: url(\"" + ws.imageUnchecked + "\");}";
			if (!lastCheckboxCss.isEmpty())
				lastCheckbox->setStyleSheet(lastCheckboxCss);

			lastCheckbox->setProperty("guid_checkbox_default", "unchecked");
			lastCheckbox->setProperty("guid_hide", false);

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			ADD_WIDGET_TO_FORM(lastCheckboxLabel, lastCheckbox)
		}

		// QLineEdit: --add-entry
		else if (args.at(i) == "--add-entry") {
			SWITCH_FORM_WIDGET("entry")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastEntry = new QLineEdit(dlg);
			lastWidget = lastEntry;
			lastEntryLabel = new QLabel(next_arg);

			lastEntry->setProperty("guid_hide", false);

			ADD_WIDGET_TO_FORM(lastEntryLabel, lastEntry)
		}

		// QFileDialog: --add-file-selection
		else if (args.at(i) == "--add-file-selection") {
			SWITCH_FORM_WIDGET("file-sel")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastFileSel = new QFileDialog();
			lastFileSelLabel = new QLabel(next_arg);

			QString lastFileSelButtonText = tr("Select");
			if (!ws.buttonText.isEmpty())
				lastFileSelButtonText = ws.buttonText;
			lastFileSelButton = new QPushButton(lastFileSelButtonText, lastFileSelContainer);

			lastFileSelEntry = new QLineEdit(lastFileSelContainer);

			lastWidget = lastFileSelEntry;
			lastWidgetId = "file-sel";

			lastFileSelLayout = new QHBoxLayout();
			lastFileSelLayout->setContentsMargins(0, 0, 0, 0);
			lastFileSelLayout->addWidget(lastFileSelButton);
			lastFileSelLayout->addWidget(lastFileSelEntry);

			lastFileSelContainer = new QWidget();
			lastFileSelContainer->setProperty("guid_file_sel_container", true);
			lastFileSelContainer->setLayout(lastFileSelLayout);

			lastFileSel->setViewMode(
			    guidQSsettings.value("FileDetails", false).toBool()
			        ? QFileDialog::Detail
			        : QFileDialog::List);
			lastFileSel->setFileMode(QFileDialog::ExistingFile);
			lastFileSel->setOption(QFileDialog::DontUseNativeDialog);
			lastFileSel->setFilter(
			    QDir::AllDirs | QDir::AllEntries | QDir::Hidden | QDir::System);
			lastFileSel->setProperty(
			    "guid_file_sel_separator",
			    dlg->property("guid_separator").toString());
			lastFileSel->setProperty("guid_hide", false);

			QVariantList guidBookmarksList = guidQSsettings.value("Bookmarks").toList();
			QList<QUrl> lastFileSelBookmarks;
			for (int j = 0; j < guidBookmarksList.count(); ++j)
				lastFileSelBookmarks << guidBookmarksList.at(j).toUrl();
			if (!lastFileSelBookmarks.isEmpty())
				lastFileSel->setSidebarUrls(lastFileSelBookmarks);

			QObject::connect(
			    lastFileSelButton, &QPushButton::clicked,
			    [=]() {
				    if (lastFileSel->exec()) {
					    QStringList files = lastFileSel->selectedFiles();
					    QString text = files.join(
					        lastFileSel->property("guid_file_sel_separator").toString());
					    lastFileSelEntry->setText(text);
				    }
			    });

			ADD_WIDGET_TO_FORM(lastFileSelLabel, lastFileSelContainer)
		}

		// QMenuBar: --add-menu
		else if (args.at(i) == "--add-menu") {
			if (lastWidgetId.isEmpty() && lastColumn.isEmpty()) {
				lastMenuIsTopMenu = true;
				formsSettings.hasTopMenu = true;
			} else {
				lastMenuIsTopMenu = false;
			}

			SWITCH_FORM_WIDGET("menu")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastMenu = new QMenuBar();
			lastWidget = lastMenu;
			lastMenuLabel = new QLabel(ws.addLabel);

			lastMenu->setProperty("guid_hide", false);

			if (lastMenuIsTopMenu)
				lastMenu->setStyleSheet("background: white; border-top: 1px solid #F0F0F0;");

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			// Menu items

			QStringList menuItemsMainLevel = next_arg.split('|');
			QStringList menuItemChildren;

			QStringList menuItemData;
			QString menuItemName;
			int menuItemExitCode;
			QString menuItemCommand;
			bool menuItemCommandPrintOutput;
			QString menuItemIcon;

			for (int j = 0; j < menuItemsMainLevel.size(); ++j) {
				menuItemName = "";
				menuItemExitCode = -1;
				menuItemCommand = "";
				menuItemCommandPrintOutput = false;
				menuItemIcon = "";

				if (menuItemsMainLevel.at(j).contains('#')) {
					menuItemData = menuItemsMainLevel.at(j).section('#', 0, 0).split(';');
					menuItemChildren << menuItemsMainLevel.at(j).section('#', 1, -1).split('#');
				} else {
					menuItemData = menuItemsMainLevel.at(j).split(';');
				}

				SET_FORMS_MENU_ITEM_DATA

				if (menuItemName.isEmpty())
					continue;

				if (!ok)
					menuItemExitCode = -1;

				if (!ws.sep.isEmpty() && j > 0) {
					auto* menuSep = new QAction(ws.sep, this);
					menuSep->setDisabled(true);
					lastMenu->addAction(menuSep);
				}

				// Menu with submenu items (first level elements are added as QMenu)
				if (!menuItemChildren.isEmpty()) {
					QMenu* menuItem = new QMenu(menuItemName);
					lastMenu->addMenu(menuItem);

					for (int k = 0; k < menuItemChildren.size(); ++k) {
						menuItemName = "";
						menuItemExitCode = -1;
						menuItemCommand = "";
						menuItemCommandPrintOutput = false;
						menuItemIcon = "";

						menuItemData = menuItemChildren.at(k).split(';');
						SET_FORMS_MENU_ITEM_DATA

						if (menuItemName.isEmpty())
							continue;

						if (menuItemName == "guidAddSeparator") {
							menuItem->addSeparator();
							continue;
						}

						if (!ok)
							menuItemExitCode = -1;

						QAction* menuAction = new QAction(menuItemName, this);

						menuAction->setIcon(getMenuItemIcon(menuItemIcon));

						menuAction->setProperty("guid_menu_item_name", menuItemName);
						menuAction->setProperty("guid_menu_item_exit_code", menuItemExitCode);
						menuAction->setProperty("guid_menu_item_command", menuItemCommand);
						menuAction->setProperty("guid_menu_item_command_print_output", menuItemCommandPrintOutput);

						menuItem->addAction(menuAction);

						connect(menuAction, SIGNAL(triggered()), this, SLOT(afterMenuClick()), Qt::UniqueConnection);
					}

					menuItemChildren.clear();
				}

				// Menu without submenu items (first level elements are added as QAction)
				else {
					QAction* menuAction = new QAction(menuItemName, this);
					menuAction->setProperty("guid_menu_item_name", menuItemName);
					menuAction->setProperty("guid_menu_item_exit_code", menuItemExitCode);
					menuAction->setProperty("guid_menu_item_command", menuItemCommand);
					menuAction->setProperty("guid_menu_item_command_print_output", menuItemCommandPrintOutput);

					lastMenu->addAction(menuAction);

					connect(menuAction, SIGNAL(triggered()), this, SLOT(afterMenuClick()), Qt::UniqueConnection);
				}
			}

			ADD_WIDGET_TO_FORM(lastMenuLabel, lastMenu)
		}

		// QLineEdit: --add-password
		else if (args.at(i) == "--add-password") {
			SWITCH_FORM_WIDGET("password")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastPassword = new QLineEdit(dlg);
			lastWidget = lastPassword;
			lastPasswordLabel = new QLabel(next_arg);

			lastPassword->setEchoMode(QLineEdit::Password);
			lastPassword->setProperty("guid_hide", false);

			ADD_WIDGET_TO_FORM(lastPasswordLabel, lastPassword)
		}

		// QSpinBox: --add-spin-box
		else if (args.at(i) == "--add-spin-box") {
			SWITCH_FORM_WIDGET("spin-box")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastSpinBox = new QSpinBox();
			lastWidget = lastSpinBox;
			lastSpinBoxLabel = new QLabel(next_arg);

			lastSpinBox->setProperty("guid_hide", false);
			lastSpinBox->setProperty("guid_spin_box_default", INT_MIN);

			ADD_WIDGET_TO_FORM(lastSpinBoxLabel, lastSpinBox)
		}

		// QDoubleSpinBox: --add-double-spin-box
		else if (args.at(i) == "--add-double-spin-box") {
			SWITCH_FORM_WIDGET("double-spin-box")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastDoubleSpinBox = new QDoubleSpinBox();
			lastWidget = lastDoubleSpinBox;
			lastDoubleSpinBoxLabel = new QLabel(next_arg);

			QLocale dv_locale(QLocale::C);
			dv_locale.setNumberOptions(QLocale::RejectGroupSeparator);
			lastDoubleSpinBox->setLocale(dv_locale);

			lastDoubleSpinBox->setProperty("guid_hide", false);
			lastDoubleSpinBox->setProperty("guid_double_spin_box_default", -DBL_MAX);

			ADD_WIDGET_TO_FORM(lastDoubleSpinBoxLabel, lastDoubleSpinBox)
		}

		// QLabel: --add-text
		else if (args.at(i) == "--add-text") {
			SWITCH_FORM_WIDGET("text")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastText = new QLabel();
			lastWidget = lastText;
			lastTextLabel = new QLabel(ws.addLabel);

			lastText->setProperty("guid_hide", false);
			lastText->setProperty("guid_text_content", "");

			lastText->setProperty("guid_text_monitor_marker_file_1", "");
			lastText->setProperty("guid_text_monitor_marker_file_2", "");
			lastText->setProperty("guid_text_monitor_marker_file_3", "");
			lastText->setProperty("guid_text_monitor_marker_file_4", "");
			lastText->setProperty("guid_text_monitor_marker_file_5", "");
			lastText->setProperty("guid_text_monitor_marker_file_6", "");
			lastText->setProperty("guid_text_monitor_marker_file_7", "");
			lastText->setProperty("guid_text_monitor_marker_file_8", "");
			lastText->setProperty("guid_text_monitor_marker_file_9", "");

			lastText->setProperty("guid_text_monitor_var_name_1", "");
			lastText->setProperty("guid_text_monitor_var_name_2", "");
			lastText->setProperty("guid_text_monitor_var_name_3", "");
			lastText->setProperty("guid_text_monitor_var_name_4", "");
			lastText->setProperty("guid_text_monitor_var_name_5", "");
			lastText->setProperty("guid_text_monitor_var_name_6", "");
			lastText->setProperty("guid_text_monitor_var_name_7", "");
			lastText->setProperty("guid_text_monitor_var_name_8", "");
			lastText->setProperty("guid_text_monitor_var_name_9", "");

			lastText->setProperty("guid_text_def_marker_val_1", "");
			lastText->setProperty("guid_text_def_marker_val_2", "");
			lastText->setProperty("guid_text_def_marker_val_3", "");
			lastText->setProperty("guid_text_def_marker_val_4", "");
			lastText->setProperty("guid_text_def_marker_val_5", "");
			lastText->setProperty("guid_text_def_marker_val_6", "");
			lastText->setProperty("guid_text_def_marker_val_7", "");
			lastText->setProperty("guid_text_def_marker_val_8", "");
			lastText->setProperty("guid_text_def_marker_val_9", "");

			lastText->setProperty("guid_text_markers_set", false);

			lastText->setContentsMargins(0, 3, 0, 0);
			lastText->setTextInteractionFlags(lastText->textInteractionFlags() | Qt::TextSelectableByMouse);

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			QString lastTextContent = next_arg;
			if (ws.image.startsWith(":/") || QFile::exists(ws.image)) {
				QString lastTextImageSize = "";
				if (ws.imageHeight > 0)
					lastTextImageSize += QString(" height=\"%1\"").arg(ws.imageHeight);
				if (ws.imageWidth > 0)
					lastTextImageSize += QString(" width=\"%1\"").arg(ws.imageWidth);

				lastTextContent = "<table><tr>"
				                  "<td><img src=\""
				    + ws.image + "\"" + lastTextImageSize + " /></td>"
				                                            "<td style=\"padding-left: 5px; vertical-align: middle;\">"
				    + next_arg + "</td>"
				                 "</tr></table>";
			}
			lastText->setText(lastTextContent);

			if (!ws.monitorMarkerFile1.isEmpty() || !ws.monitorMarkerFile2.isEmpty() || !ws.monitorMarkerFile3.isEmpty() || !ws.monitorMarkerFile4.isEmpty() || !ws.monitorMarkerFile5.isEmpty() || !ws.monitorMarkerFile6.isEmpty() || !ws.monitorMarkerFile7.isEmpty() || !ws.monitorMarkerFile8.isEmpty() || !ws.monitorMarkerFile9.isEmpty()) {
				lastText->setProperty("guid_text_content", lastTextContent);

				if (!ws.monitorMarkerFile1.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_1", ws.monitorMarkerFile1);
					if (QFile::exists(ws.monitorMarkerFile1)) {
						textWatcher->addPath(ws.monitorMarkerFile1);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName1.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_1", ws.monitorVarName1);

					if (!ws.defMarkerVal1.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_1", ws.defMarkerVal1);
				}

				if (!ws.monitorMarkerFile2.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_2", ws.monitorMarkerFile2);
					if (QFile::exists(ws.monitorMarkerFile2)) {
						textWatcher->addPath(ws.monitorMarkerFile2);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName2.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_2", ws.monitorVarName2);

					if (!ws.defMarkerVal2.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_2", ws.defMarkerVal2);
				}

				if (!ws.monitorMarkerFile3.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_3", ws.monitorMarkerFile3);
					if (QFile::exists(ws.monitorMarkerFile3)) {
						textWatcher->addPath(ws.monitorMarkerFile3);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName3.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_3", ws.monitorVarName3);

					if (!ws.defMarkerVal3.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_3", ws.defMarkerVal3);
				}

				if (!ws.monitorMarkerFile4.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_4", ws.monitorMarkerFile4);
					if (QFile::exists(ws.monitorMarkerFile4)) {
						textWatcher->addPath(ws.monitorMarkerFile4);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName4.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_4", ws.monitorVarName4);

					if (!ws.defMarkerVal4.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_4", ws.defMarkerVal4);
				}

				if (!ws.monitorMarkerFile5.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_5", ws.monitorMarkerFile5);
					if (QFile::exists(ws.monitorMarkerFile5)) {
						textWatcher->addPath(ws.monitorMarkerFile5);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName5.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_5", ws.monitorVarName5);

					if (!ws.defMarkerVal5.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_5", ws.defMarkerVal5);
				}

				if (!ws.monitorMarkerFile6.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_6", ws.monitorMarkerFile6);
					if (QFile::exists(ws.monitorMarkerFile6)) {
						textWatcher->addPath(ws.monitorMarkerFile6);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName6.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_6", ws.monitorVarName6);

					if (!ws.defMarkerVal6.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_6", ws.defMarkerVal6);
				}

				if (!ws.monitorMarkerFile7.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_7", ws.monitorMarkerFile7);
					if (QFile::exists(ws.monitorMarkerFile7)) {
						textWatcher->addPath(ws.monitorMarkerFile7);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName7.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_7", ws.monitorVarName7);

					if (!ws.defMarkerVal7.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_7", ws.defMarkerVal7);
				}

				if (!ws.monitorMarkerFile8.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_8", ws.monitorMarkerFile8);
					if (QFile::exists(ws.monitorMarkerFile8)) {
						textWatcher->addPath(ws.monitorMarkerFile8);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName8.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_8", ws.monitorVarName8);

					if (!ws.defMarkerVal8.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_8", ws.defMarkerVal8);
				}

				if (!ws.monitorMarkerFile9.isEmpty()) {
					lastText->setProperty("guid_text_monitor_marker_file_9", ws.monitorMarkerFile9);
					if (QFile::exists(ws.monitorMarkerFile9)) {
						textWatcher->addPath(ws.monitorMarkerFile9);
						connect(textWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateText(QString)), Qt::UniqueConnection);
					}

					if (!ws.monitorVarName9.isEmpty())
						lastText->setProperty("guid_text_monitor_var_name_9", ws.monitorVarName9);

					if (!ws.defMarkerVal9.isEmpty())
						lastText->setProperty("guid_text_def_marker_val_9", ws.defMarkerVal9);
				}

				setText(lastText);
			}

			ADD_WIDGET_TO_FORM(lastTextLabel, lastText)
		}

		// QLabel: --add-hrule
		else if (args.at(i) == "--add-hrule") {
			SWITCH_FORM_WIDGET("hrule")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastHRule = new QLabel();
			lastWidget = lastHRule;
			lastHRuleLabel = new QLabel(ws.addLabel);

			lastHRule->setProperty("guid_hide", false);

			lastHRuleCss = QString("color: " + next_arg + ";");
			lastHRule->setContentsMargins(0, 0, 0, 0);
			lastHRule->setFrameShape(QFrame::HLine);
			lastHRule->setStyleSheet(lastHRuleCss);

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			ADD_WIDGET_TO_FORM(lastHRuleLabel, lastHRule)
		}

		// QLabel: --add-vspacer
		else if (args.at(i) == "--add-vspacer") {
			SWITCH_FORM_WIDGET("vspacer")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastVSpacer = new QLabel();
			lastWidget = lastVSpacer;
			lastVSpacerLabel = new QLabel(ws.addLabel);

			lastVSpacerHeight = next_arg.toInt();
			lastVSpacerHeight -= wSpacing;
			if (lastVSpacerHeight < 0)
				lastVSpacerHeight = 0;
			lastVSpacer->setFixedHeight(lastVSpacerHeight);
			lastVSpacer->setContentsMargins(0, 0, 0, 0);

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			ADD_WIDGET_TO_FORM(lastVSpacerLabel, lastVSpacer)
		}

		// QTextEdit: --add-text-info
		else if (args.at(i) == "--add-text-info") {
			SWITCH_FORM_WIDGET("text-info")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastTextInfo = new FormTextField<QTextEdit>();
			lastWidget = lastTextInfo;
			lastTextInfoLabel = new QLabel(next_arg);

			lastTextInfo->setTextInteractionFlags(Qt::TextEditorInteraction);
			lastTextInfo->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
			lastTextInfo->setProperty("guid_text_info_nsep", "");
			lastTextInfo->setProperty("guid_text_read_only", true);
			lastTextInfo->setProperty("guid_text_format", "guess");
			lastTextInfo->setProperty("guid_text_curl_path", "");
			lastTextInfo->setProperty("guid_text_filename", "");
			lastTextInfo->setProperty("guid_text_monitor_file", false);
			lastTextInfo->setProperty("guid_text_is_url", false);
			lastTextInfo->setProperty("guid_text_height", -1);
			lastTextInfo->setProperty("guid_hide", false);

			ADD_WIDGET_TO_FORM(lastTextInfoLabel, lastTextInfo)
		}

		// QTextBrowser: --add-text-browser
		else if (args.at(i) == "--add-text-browser") {
			SWITCH_FORM_WIDGET("text-browser")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastTextBrowser = new FormTextField<QTextBrowser>();
			lastWidget = lastTextBrowser;
			lastTextBrowserLabel = new QLabel(next_arg);

			lastTextBrowser->setOpenLinks(true);
			lastTextBrowser->setOpenExternalLinks(true);
			lastTextBrowser->setTextInteractionFlags(Qt::TextBrowserInteraction);
			lastTextBrowser->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
			lastTextBrowser->setProperty("guid_text_read_only", true);
			lastTextBrowser->setProperty("guid_text_format", "html");
			lastTextBrowser->setProperty("guid_text_curl_path", "");
			lastTextBrowser->setProperty("guid_text_filename", "");
			lastTextBrowser->setProperty("guid_text_monitor_file", false); // Not supported yet
			lastTextBrowser->setProperty("guid_text_is_url", false);
			lastTextBrowser->setProperty("guid_text_height", -1);
			lastTextBrowser->setProperty("guid_hide", false);

			ADD_WIDGET_TO_FORM(lastTextBrowserLabel, lastTextBrowser)
		}

		// QComboBox: --add-combo
		else if (args.at(i) == "--add-combo") {
			SWITCH_FORM_WIDGET("combo")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastCombo = new QComboBox(dlg);
			lastWidget = lastCombo;
			lastComboLabel = new QLabel(next_arg);

			lastCombo->setProperty("guid_hide", false);
			lastCombo->setProperty("guid_file_sep", "");
			lastCombo->setProperty("guid_file_path", "");
			lastCombo->setProperty("guid_monitor_file", false);
			lastCombo->setProperty("guid_combo_default_index", 0);

			ADD_WIDGET_TO_FORM(lastComboLabel, lastCombo)

			lastCombo->addItems(lastComboGList.val);
		}

		// QTreeWidget: --add-list
		else if (args.at(i) == "--add-list") {
			SWITCH_FORM_WIDGET("list")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			buildFormsList(&lastList, lastListGList, lastListColumns, lastListHeader, lastListFlags, lastListHeight);

			lastList = new QTreeWidget(dlg);
			lastWidget = lastList;
			lastListLabel = new QLabel(next_arg);

			lastList->setContextMenuPolicy(Qt::CustomContextMenu);
			lastList->setAutoScroll(false);
			connect(lastList, SIGNAL(customContextMenuRequested(const QPoint&)), SLOT(listMenu(const QPoint&)));

			lastListButton = new QPushButton();
			lastListLayout = new QFormLayout();
			lastListContainer = new QWidget();

			lastList->setProperty("guid_hide", false);
			lastList->setProperty("guid_file_sep", "");
			lastList->setProperty("guid_file_path", "");
			lastList->setProperty("guid_monitor_file", false);
			lastList->setProperty("guid_list_add_value", "");
			lastList->setProperty("guid_list_print_values_mode", "selected");
			lastList->setProperty("guid_list_selection_type", "");
			lastList->setProperty("guid_list_print_column", "1");
			lastList->setProperty("guid_list_read_only_columns", "");
			lastList->setProperty("guid_list_read_only_columns_mark", false);
			lastList->setProperty("guid_list_sortable", false);
			lastList->setProperty("guid_list_copy_column", ws.copyColumn);
			lastList->setProperty("guid_list_stretch_column", ws.stretchColumn);
			lastList->setProperty("guid_list_exclude_from_output", false);
			lastList->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
			lastList->header()->setStretchLastSection(true);

			lastListLayout->addRow(lastList);
			lastListLayout->setSpacing(0);
			lastListLayout->setContentsMargins(0, 0, 0, 0);

			if (ws.addNewRowButton) {
				QString lastListButtonText = tr("Add row");
				if (!ws.buttonText.isEmpty())
					lastListButtonText = ws.buttonText;
				lastListButton = new QPushButton(lastListButtonText, lastList);
				connect(lastListButton, SIGNAL(clicked()), this, SLOT(addListRow()), Qt::UniqueConnection);

				lastListLayout->addRow(lastListButton);
				lastListLayout->setAlignment(lastListButton, Qt::AlignLeft);
			}

			lastList->setProperty("guid_list_exclude_from_output", ws.excludeFromOutput);

			lastListContainer->setLayout(lastListLayout);
			lastListContainer->setProperty("guid_list_container", true);

			ADD_WIDGET_TO_FORM(lastListLabel, lastListContainer)
		}

		// QrCode: --add-qr-code
		else if (args.at(i) == "--add-qr-code") {
			SWITCH_FORM_WIDGET("qr-code")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastQRCodeContainer = new QLabel();
			lastWidget = lastQRCodeContainer;
			lastQRCodeLabel = new QLabel(ws.addLabel);

			lastQRCodeContainer->setProperty("guid_hide", false);

			if (ws.addLabel.isEmpty())
				ws.hideLabel = true;

			lastQRCodeContainer->setProperty("guid_qr_code_text", next_arg);
			lastQRCodeContainer->setProperty("guid_qr_code_size", ws.size);
			lastQRCodeContainer->setProperty("guid_qr_code_err_corr_level", ws.errCorrLevel);
			lastQRCodeContainer->setProperty("guid_qr_code_file_path", ws.monitorFilePath);
			lastQRCodeContainer->setProperty("guid_qr_code_line", ws.monitorLine);
			lastQRCodeContainer->setProperty("guid_qr_code_col", ws.monitorCol);
			lastQRCodeContainer->setProperty("guid_qr_code_col_sep", ws.monitorColSep);

			if (QFile::exists(ws.monitorFilePath)) {
				qrCodeWatcher->addPath(ws.monitorFilePath);
				connect(qrCodeWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateQRCode(QString)), Qt::UniqueConnection);
			}

			createQRCode(lastQRCodeContainer);

			ADD_WIDGET_TO_FORM(lastQRCodeLabel, lastQRCodeContainer)
		}

		// QSlider: --add-scale
		else if (args.at(i) == "--add-scale") {
			SWITCH_FORM_WIDGET("scale")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastScale = new QSlider(Qt::Horizontal, dlg);
			lastWidget = lastScale;
			lastScaleLabel = new QLabel(next_arg);

			lastScale->setProperty("guid_hide", false);
			lastScale->setProperty("guid_scale_default", INT_MIN);
			lastScale->setRange(0, 100);
			lastScaleVal = new QLabel(dlg);
			lastScaleVal->setNum(0);
			connect(lastScale, SIGNAL(valueChanged(int)), lastScaleVal, SLOT(setNum(int)));

			scaleHBoxLayout = new QHBoxLayout();
			scaleHBoxLayout->setContentsMargins(0, 0, 0, 0);
			scaleHBoxLayout->addWidget(lastScale);
			scaleHBoxLayout->addWidget(lastScaleVal);

			scaleContainer = new QWidget();
			scaleContainer->setProperty("guid_scale_container", true);
			scaleContainer->setLayout(scaleHBoxLayout);

			ADD_WIDGET_TO_FORM(lastScaleLabel, scaleContainer)
		}

		// QLabel: --text (form label)
		else if (args.at(i) == "--text") {
			SWITCH_FORM_WIDGET("form-label")
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			lastWidget = nullptr;

			formLabel->setText(labelText(next_arg));
			formLabel->setVisible(true);

			formsSettings.hasLabel = true;
			formsSettings.hasTopMenu = false;
		}

		/********************************************************************************
         * CONTAINER SETTINGS
         ********************************************************************************/

		/******************************
         * col1 || col2
         ******************************/

		// --add-hspacer
		else if (args.at(i) == "--add-hspacer") {
			next_arg = NEXT_ARG;
			QString hSpacer = next_arg;
			if (lastColumn == "col1") {
				col1HSpacer = hSpacer;
			} else if (lastColumn == "col2") {
				col2HSpacer = hSpacer;
			} else {
				WARN_UNKNOWN_ARG("--col1");
			}
		}

		// --valign
		else if (args.at(i) == "--valign") {
			next_arg = NEXT_ARG;
			if (lastColumn == "col1" || lastColumn == "col2") {
				QString alignment = next_arg;
				Qt::AlignmentFlag colVAlignFlag;
				if (alignment == "top") {
					colVAlignFlag = Qt::AlignTop;
				} else if (alignment == "center") {
					colVAlignFlag = Qt::AlignVCenter;
				} else if (alignment == "bottom") {
					colVAlignFlag = Qt::AlignBottom;
				} else if (alignment == "baseline") {
					colVAlignFlag = Qt::AlignBaseline;
				} else {
					qOutErr << m_prefixErr + "argument --valign: unknown value " << alignment << Qt::endl;
				}

				if (lastColumn == "col1") {
					col1VAlignFlag = colVAlignFlag;
				} else if (lastColumn == "col2") {
					col2VAlignFlag = colVAlignFlag;
				}
			} else {
				WARN_UNKNOWN_ARG("--col1");
			}
		}

		/******************************
         * tab
         ******************************/

		// --tab-visible || --tab-selected
		else if (args.at(i) == "--tab-visible" || args.at(i) == "--tab-selected") {
			if (!lastTabName.isEmpty()) {
				lastTabBar->setCurrentIndex(lastTabIndex);
			} else {
				WARN_UNKNOWN_ARG("--tab");
			}
		}

		/********************************************************************************
         * WIDGET SETTINGS
         ********************************************************************************/

		/******************************
         * calendar || checkbox || entry || file-sel || menu || password || spin-box || double-spin-box ||
         * qr-code || scale || combo || list || text || hrule || text-info || text-browser
         ******************************/

		// --hide
		else if (args.at(i) == "--hide") {
			if (lastWidgetId == "calendar" || lastWidgetId == "checkbox" || lastWidgetId == "entry" || lastWidgetId == "file-sel" || lastWidgetId == "menu" || lastWidgetId == "password" || lastWidgetId == "spin-box" || lastWidgetId == "double-spin-box" || lastWidgetId == "qr-code" || lastWidgetId == "scale" || lastWidgetId == "combo" || lastWidgetId == "list" || lastWidgetId == "text" || lastWidgetId == "hrule" || lastWidgetId == "text-info" || lastWidgetId == "text-browser") {
				QSizePolicy hideSizePolicy = lastWidget->sizePolicy();
				hideSizePolicy.setRetainSizeWhenHidden(true);
				lastWidget->setSizePolicy(hideSizePolicy);
				lastWidget->setProperty("guid_hide", true);
				lastWidget->hide();
			} else {
				WARN_UNKNOWN_ARG("--add-entry");
			}
		}

		/******************************
         * checkbox
         ******************************/

		// --checked
		else if (args.at(i) == "--checked") {
			if (lastWidgetId == "checkbox") {
				lastCheckbox->setCheckState(Qt::Checked);
				lastCheckbox->setProperty("guid_checkbox_default", "checked");
			} else {
				WARN_UNKNOWN_ARG("--add-checkbox");
			}
		}

		/******************************
         * calendar || checkbox || entry || password || spin-box || double-spin-box || scale || combo || list || text-info || file-sel
         ******************************/

		// --var
		else if (args.at(i) == "--var") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "calendar" || lastWidgetId == "checkbox" || lastWidgetId == "entry" || lastWidgetId == "password" || lastWidgetId == "spin-box" || lastWidgetId == "double-spin-box" || lastWidgetId == "scale" || lastWidgetId == "combo" || lastWidgetId == "list" || lastWidgetId == "text-info" || lastWidgetId == "file-sel") {
				lastWidgetVar = next_arg;
			} else {
				WARN_UNKNOWN_ARG("--add-entry");
			}
		}

		/******************************
         * entry
         ******************************/

		// --entry-text
		else if (args.at(i) == "--entry-text") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "entry")
				lastEntry->setText(next_arg);
			else
				WARN_UNKNOWN_ARG("--add-entry");
		}

		// --entry-suggestion-label
		else if (args.at(i) == "--entry-suggestion-label") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "entry")
				lastEntry->setProperty("guid_entry_suggestion_label", next_arg);
			else
				WARN_UNKNOWN_ARG("--add-entry");
		}

		// --entry-suggestion
		else if (args.at(i) == "--entry-suggestion") {
			next_arg = NEXT_ARG;
			if (lastWidgetId != "entry") {
				WARN_UNKNOWN_ARG("--add-entry");
			} else if (!next_arg.isEmpty()) {
				QWidget* container = lastEntry->parentWidget();
				if (!container->property("guid_entry_container").toBool()) {
					container = new QWidget(dlg);
					container->setProperty("guid_entry_container", true);
					container->setMaximumWidth(lastEntry->maximumWidth());

					QList<QLayout*> entryLayouts = { columnsLayout, lastGroupLayout, lastTabLayout, headerLayout, statusBarLayout, fl };
					foreach (QLayout* entryLayout, entryLayouts) {
						if (!entryLayout || entryLayout->indexOf(lastEntry) == -1)
							continue;
						delete entryLayout->replaceWidget(lastEntry, container, Qt::FindDirectChildrenOnly);
						break;
					}

					QVBoxLayout* containerLayout = new QVBoxLayout(container);
					containerLayout->setContentsMargins(0, 0, 0, 0);
					containerLayout->setSpacing(2);
					containerLayout->addWidget(lastEntry);

					// Keep the label aligned with the entry, and not with the whole container.
					if (!columnsLayout || columnsLayout->indexOf(lastEntryLabel) == -1) {
						int margin = (lastEntry->sizeHint().height() - lastEntryLabel->sizeHint().height()) / 2;
						lastEntryLabel->setAlignment((lastEntryLabel->alignment() & Qt::AlignHorizontal_Mask) | Qt::AlignTop);
						lastEntryLabel->setContentsMargins(0, qMax(0, margin), 0, 0);
					}
				}

				QString suggestionLabel = lastEntry->property("guid_entry_suggestion_label").toString();
				if (!suggestionLabel.isEmpty() && !Qt::mightBeRichText(suggestionLabel))
					suggestionLabel = suggestionLabel.toHtmlEscaped();
				if (!suggestionLabel.isEmpty())
					suggestionLabel += " ";

				QLabel* suggestion = new QLabel(suggestionLabel + "<a href=\"#\">" + next_arg.toHtmlEscaped() + "</a>");
				suggestion->setTextFormat(Qt::RichText);
				suggestion->setWordWrap(true);
				suggestion->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
				container->layout()->addWidget(suggestion);

				QLineEdit* entry = lastEntry;
				connect(suggestion, &QLabel::linkActivated, entry, [entry, next_arg]() {
					entry->selectAll();
					entry->insert(next_arg);
					entry->setFocus();
				});
			}
		}

		// --int
		else if (args.at(i) == "--int") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "entry") {
				lastEntry->setValidator(new QIntValidator(INT_MIN, INT_MAX, this));
				lastEntry->setText(QString::number(next_arg.toInt()));
			} else {
				WARN_UNKNOWN_ARG("--add-entry");
			}
		}

		// --float
		else if (args.at(i) == "--float") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "entry") {
				QLocale dv_locale(QLocale::C);
				dv_locale.setNumberOptions(QLocale::RejectGroupSeparator);

				QDoubleValidator* dv = new QDoubleValidator(DBL_MIN, DBL_MAX, 2, this);
				dv->setNotation(QDoubleValidator::StandardNotation);
				dv->setLocale(dv_locale);

				lastEntry->setValidator(dv);
				lastEntry->setText(QString::number(next_arg.toDouble(), 'f', 2));
			} else {
				WARN_UNKNOWN_ARG("--add-entry");
			}
		}

		/******************************
         * entry || file-sel || qr-code || text || hrule || password || spin-box || double-spin-box || combo ||
         * list || text-browser || text-info
         ******************************/

		// --field-width
		else if (args.at(i) == "--field-width") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "entry") {
				lastEntry->setMaximumWidth(next_arg.toInt());
				if (lastEntry->parentWidget()->property("guid_entry_container").toBool())
					lastEntry->parentWidget()->setMaximumWidth(next_arg.toInt());
			} else if (lastWidgetId == "file-sel") {
				lastFileSelContainer->setMaximumWidth(next_arg.toInt());
			} else if (lastWidgetId == "qr-code") {
				lastQRCodeContainer->setFixedWidth(next_arg.toInt());
			} else if (lastWidgetId == "text") {
				lastText->setMaximumWidth(next_arg.toInt());
				lastText->setWordWrap(true);
			} else if (lastWidgetId == "hrule") {
				lastHRule->setMaximumWidth(next_arg.toInt());
			} else if (lastWidgetId == "password") {
				lastPassword->setMaximumWidth(next_arg.toInt());
			} else if (lastWidgetId == "spin-box") {
				lastSpinBox->setFixedWidth(next_arg.toInt());
			} else if (lastWidgetId == "double-spin-box") {
				lastDoubleSpinBox->setFixedWidth(next_arg.toInt());
			} else if (lastWidgetId == "combo") {
				if (next_arg == "auto") {
					lastCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
					lastCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
					lastCombo->setProperty("guid_combo_auto_width", true);
				} else {
					lastCombo->setFixedWidth(next_arg.toInt());
				}
			} else if (lastWidgetId == "list") {
				lastList->setFixedWidth(next_arg.toInt());
			} else if (lastWidgetId == "text-browser") {
				lastTextBrowser->setFixedWidth(next_arg.toInt());
			} else if (lastWidgetId == "text-info") {
				lastTextInfo->setFixedWidth(next_arg.toInt());
			} else {
				WARN_UNKNOWN_ARG("--add-entry");
			}
		}

		/******************************
         * spin-box || double-spin-box
         ******************************/

		// --prefix
		else if (args.at(i) == "--prefix") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "spin-box")
				lastSpinBox->setPrefix(next_arg);
			else if (lastWidgetId == "double-spin-box")
				lastDoubleSpinBox->setPrefix(next_arg);
			else
				WARN_UNKNOWN_ARG("--add-spin-box");
		}

		// --suffix
		else if (args.at(i) == "--suffix") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "spin-box")
				lastSpinBox->setSuffix(next_arg);
			else if (lastWidgetId == "double-spin-box")
				lastDoubleSpinBox->setSuffix(next_arg);
			else
				WARN_UNKNOWN_ARG("--add-spin-box");
		}

		/******************************
         * double-spin-box
         ******************************/

		// --decimals
		else if (args.at(i) == "--decimals") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "double-spin-box")
				lastDoubleSpinBox->setDecimals(next_arg.toInt());
			else
				WARN_UNKNOWN_ARG("--add-double-spin-box");
		}

		/******************************
         * spin-box || double-spin-box || scale
         ******************************/

		// --value
		else if (args.at(i) == "--value") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "spin-box") {
				lastSpinBox->setValue(next_arg.toInt());
				lastSpinBox->setProperty("guid_spin_box_default", next_arg.toInt());
			} else if (lastWidgetId == "double-spin-box") {
				lastDoubleSpinBox->setValue(next_arg.toDouble());
				lastDoubleSpinBox->setProperty("guid_double_spin_box_default", next_arg.toDouble());
			} else if (lastWidgetId == "scale") {
				lastScale->setValue(next_arg.toInt());
				lastScale->setProperty("guid_scale_default", next_arg.toInt());
			} else {
				WARN_UNKNOWN_ARG("--add-spin-box");
			}
		}

		// --min-value
		else if (args.at(i) == "--min-value") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "spin-box") {
				lastSpinBox->setMinimum(next_arg.toInt());
			} else if (lastWidgetId == "double-spin-box") {
				lastDoubleSpinBox->setMinimum(next_arg.toDouble());
			} else if (lastWidgetId == "scale") {
				lastScale->setMinimum(next_arg.toInt());
			} else {
				WARN_UNKNOWN_ARG("--add-spin-box");
			}
		}

		// --max-value
		else if (args.at(i) == "--max-value") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "spin-box") {
				lastSpinBox->setMaximum(next_arg.toInt());
			} else if (lastWidgetId == "double-spin-box") {
				lastDoubleSpinBox->setMaximum(next_arg.toDouble());
			} else if (lastWidgetId == "scale") {
				lastScale->setMaximum(next_arg.toInt());
			} else {
				WARN_UNKNOWN_ARG("--add-spin-box");
			}
		}

		/******************************
         * scale
         ******************************/

		// --step
		else if (args.at(i) == "--step") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "scale")
				lastScale->setSingleStep(next_arg.toInt());
			else
				WARN_UNKNOWN_ARG("--add-scale");
		}

		// --print-partial
		else if (args.at(i) == "--print-partial") {
			if (lastWidgetId == "scale")
				connect(lastScale, SIGNAL(valueChanged(int)), SLOT(printInteger(int)));
			else
				WARN_UNKNOWN_ARG("--add-scale");
		}

		// --hide-value
		else if (args.at(i) == "--hide-value") {
			if (lastWidgetId == "scale")
				lastScaleVal->hide();
			else
				WARN_UNKNOWN_ARG("--add-scale");
		}

		/******************************
         * combo
         ******************************/

		// --combo-values
		else if (args.at(i) == "--combo-values") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (lastWidgetId == "combo") {
				lastComboGList.val = next_arg.split('|');
				lastCombo->addItems(lastComboGList.val);
				if (ws.defaultIndex > 0 && ws.defaultIndex < lastCombo->count()) {
					lastCombo->setCurrentIndex(ws.defaultIndex);
					lastCombo->setProperty("guid_combo_default_index", ws.defaultIndex);
				}
			} else {
				WARN_UNKNOWN_ARG("--add-combo");
			}
		}

		// --combo-values-from-file
		else if (args.at(i) == "--combo-values-from-file") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (lastWidgetId == "combo") {
				lastComboGList = listValuesFromFile(next_arg);

				lastCombo->setProperty("guid_file_sep", lastComboGList.fileSep);
				lastCombo->setProperty("guid_file_path", lastComboGList.filePath);
				lastCombo->setProperty("guid_monitor_file", ws.monitorFile);

				if (QFile::exists(lastComboGList.filePath)) {
					comboWatcher->addPath(lastComboGList.filePath);
					connect(comboWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateCombo(QString)), Qt::UniqueConnection);
				}

				lastCombo->addItems(lastComboGList.val);
				if (ws.defaultIndex > 0 && ws.defaultIndex < lastCombo->count()) {
					lastCombo->setCurrentIndex(ws.defaultIndex);
					lastCombo->setProperty("guid_combo_default_index", ws.defaultIndex);
				}
			} else {
				WARN_UNKNOWN_ARG("--add-combo");
			}
		}

		/******************************
         * combo || list || text-info
         ******************************/

		// --editable
		else if (args.at(i) == "--editable") {
			if (lastWidgetId == "list")
				lastListFlags |= Qt::ItemIsEditable;
			else if (lastWidgetId == "combo") {
				lastCombo->setEditable(true);
				// The default completer is case insensitive, so Qt replaces the text typed with
				// the item differing only by case (for example, "Title" becomes "title").
				lastCombo->completer()->setCaseSensitivity(Qt::CaseSensitive);
			} else if (lastWidgetId == "text-info")
				lastTextInfo->setProperty("guid_text_read_only", false);
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		/******************************
         * list || text || hrule || text-browser || text-info
         ******************************/

		// --field-height
		else if (args.at(i) == "--field-height") {
			next_arg = NEXT_ARG;
			int fieldHeight = next_arg.toInt(&ok);
			if (!ok || fieldHeight < 0)
				fieldHeight = -1;

			if (lastWidgetId == "list") {
				lastListHeight = fieldHeight;
			} else if (lastWidgetId == "text") {
				lastText->setFixedHeight(fieldHeight);
			} else if (lastWidgetId == "hrule") {
				lastHRule->setFixedHeight(fieldHeight);
			} else if (lastWidgetId == "text-browser" || lastWidgetId == "text-info") {
				if (lastWidgetId == "text-browser")
					lastTextBrowser->setProperty("guid_text_height", fieldHeight);
				else if (lastWidgetId == "text-info")
					lastTextInfo->setProperty("guid_text_height", fieldHeight);
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		/******************************
         * list
         ******************************/

		// --column-values
		else if (args.at(i) == "--column-values") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "list")
				lastListColumns = next_arg.split('|');
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --print-column
		else if (args.at(i) == "--print-column") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "list")
				lastList->setProperty("guid_list_print_column", next_arg.toLower());
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --list-values
		else if (args.at(i) == "--list-values") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "list") {
				QString lastListSeparator = "|";
				if (next_arg.startsWith("sep=") && next_arg.contains('@')) {
					lastListSeparator = getWidgetSettingQString(next_arg.section('@', 0, 0));
					next_arg = next_arg.section('@', 1);
				}
				lastListGList.val = next_arg.split(lastListSeparator);
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		// --list-values-from-file
		else if (args.at(i) == "--list-values-from-file") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "list") {
				lastListGList = listValuesFromFile(next_arg);

				lastList->setProperty("guid_list_add_value", lastListGList.addValue);
				lastList->setProperty("guid_file_sep", lastListGList.fileSep);
				lastList->setProperty("guid_file_path", lastListGList.filePath);
				lastList->setProperty("guid_monitor_file", lastListGList.monitorFile);

				if (QFile::exists(lastListGList.filePath)) {
					listWatcher->addPath(lastListGList.filePath);
					connect(listWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateList(QString)), Qt::UniqueConnection);
				}
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		// --print-values
		else if (args.at(i) == "--print-values") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "list")
				lastList->setProperty("guid_list_print_values_mode", next_arg.toLower());
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --checklist
		else if (args.at(i) == "--checklist") {
			if (lastWidgetId == "list")
				lastList->setProperty("guid_list_selection_type", "checklist");
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --radiolist
		else if (args.at(i) == "--radiolist") {
			if (lastWidgetId == "list")
				lastList->setProperty("guid_list_selection_type", "radiolist");
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --no-selection
		else if (args.at(i) == "--no-selection") {
			if (lastWidgetId == "list") {
				lastList->setSelectionMode(QAbstractItemView::NoSelection);
				lastList->setFocusPolicy(Qt::NoFocus);
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		// --read-only-columns || --read-only-column (previous name)
		else if (args.at(i) == "--read-only-columns" || args.at(i) == "--read-only-column") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (lastWidgetId == "list") {
				lastList->setProperty("guid_list_read_only_columns", next_arg);
				lastList->setProperty("guid_list_read_only_columns_mark", ws.mark);
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		// --sortable
		else if (args.at(i) == "--sortable") {
			if (lastWidgetId == "list")
				lastList->setProperty("guid_list_sortable", true);
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		// --show-header
		else if (args.at(i) == "--show-header") {
			if (lastWidgetId == "list")
				lastListHeader = true;
			else
				WARN_UNKNOWN_ARG("--add-list");
		}

		/******************************
         * list || file-sel
         ******************************/

		// --multiple
		else if (args.at(i) == "--multiple") {
			if (lastWidgetId == "list") {
				lastList->setSelectionMode(QAbstractItemView::ExtendedSelection);
			} else if (lastWidgetId == "file-sel") {
				lastFileSel->setFileMode(QFileDialog::ExistingFiles);
			} else {
				WARN_UNKNOWN_ARG("--add-list");
			}
		}

		/******************************
         * file-sel
         ******************************/

		// --directory
		else if (args.at(i) == "--directory") {
			if (lastWidgetId == "file-sel") {
				lastFileSel->setFileMode(QFileDialog::Directory);
				lastFileSel->setOption(QFileDialog::ShowDirsOnly);
			} else {
				WARN_UNKNOWN_ARG("--add-file-selection");
			}
		}

		// --file-filter
		else if (args.at(i) == "--file-filter") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "file-sel") {
				QStringList lastFileSelMimeFilters;
				QString lastFileSelMimeFilter = next_arg;
				const int lastFileSelIdx = lastFileSelMimeFilter.indexOf('|');
				if (lastFileSelIdx > -1) {
					lastFileSelMimeFilter = lastFileSelMimeFilter.left(lastFileSelIdx).trimmed() + " (" + lastFileSelMimeFilter.mid(lastFileSelIdx + 1).trimmed() + ")";
				}
				lastFileSelMimeFilters << lastFileSelMimeFilter;
				lastFileSel->setNameFilters(lastFileSelMimeFilters);
			} else {
				WARN_UNKNOWN_ARG("--add-file-selection");
			}
		}

		// --file-separator
		else if (args.at(i) == "--file-separator") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "file-sel") {
				lastFileSel->setProperty("guid_file_sel_separator", next_arg);
			} else {
				WARN_UNKNOWN_ARG("--add-file-selection");
			}
		}

		/******************************
         * form-label
         ******************************/

		// --no-bold
		else if (args.at(i) == "--no-bold") {
			formLabelInBold = false;
		}

		/******************************
         * text
         ******************************/

		// --tooltip
		else if (args.at(i) == "--tooltip") {
			next_arg = NEXT_ARG;
			lastText->setToolTip(next_arg);
		}

		// --wrap
		else if (args.at(i) == "--wrap") {
			lastText->setWordWrap(true);
		}

		/******************************
         * form-label || list || qr-code || text || text-info
         ******************************/

		// --align || --bold || --italics || --underline || --small-caps || --field-font-family || --field-font-size ||
		// --foreground-color || --background-color
		// "--font-family" and "--font-size" are the previous names of "--field-font-family" and "--field-font-size".
		else if (args.at(i) == "--align" || args.at(i) == "--bold" || args.at(i) == "--italics" || args.at(i) == "--underline" || args.at(i) == "--small-caps" || args.at(i) == "--field-font-family" || args.at(i) == "--field-font-size" || args.at(i) == "--font-family" || args.at(i) == "--font-size" || args.at(i) == "--foreground-color" || args.at(i) == "--background-color") {
			QLabel* labelToSet = NULL;
			if (lastWidgetId == "form-label") {
				labelToSet = formLabel;
			} else if (lastWidgetId == "text") {
				labelToSet = lastText;
			}

			// labelToSet
			if (labelToSet) {
				QFont fontToSet = labelToSet->font();

				if (args.at(i) == "--align") {
					next_arg = NEXT_ARG;
					QString alignment = next_arg;
					if (alignment == "left") {
						labelToSet->setAlignment(Qt::AlignLeft);
					} else if (alignment == "center") {
						labelToSet->setAlignment(Qt::AlignCenter);
					} else if (alignment == "right") {
						labelToSet->setAlignment(Qt::AlignRight);
					} else {
						qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
					}
				} else if (args.at(i) == "--bold") {
					fontToSet.setBold(true);
					labelToSet->setFont(fontToSet);
				} else if (args.at(i) == "--italics") {
					fontToSet.setItalic(true);
					labelToSet->setFont(fontToSet);
				} else if (args.at(i) == "--underline") {
					fontToSet.setUnderline(true);
					labelToSet->setFont(fontToSet);
				} else if (args.at(i) == "--small-caps") {
					fontToSet.setCapitalization(QFont::SmallCaps);
					labelToSet->setFont(fontToSet);
				} else if (args.at(i) == "--field-font-family" || args.at(i) == "--font-family") {
					next_arg = NEXT_ARG;
					fontToSet.setFamily(next_arg);
					labelToSet->setFont(fontToSet);
				} else if (args.at(i) == "--field-font-size" || args.at(i) == "--font-size") {
					next_arg = NEXT_ARG;
					double fontSize = next_arg.toDouble(&ok);
					if (ok && fontSize > 0) {
						fontToSet.setPointSizeF(fontSize);
						labelToSet->setFont(fontToSet);
					}
				} else if (args.at(i) == "--foreground-color") {
					next_arg = NEXT_ARG;
					QString foregroundColor = next_arg;
					if (foregroundColor.left(1) != "#") {
						foregroundColor = "#" + foregroundColor;
					}

					QColor* color = new QColor(0, 0, 0);
					color->setNamedColor(foregroundColor);

					QPalette labelPalette = labelToSet->palette();
					labelPalette.setColor(QPalette::WindowText, *color);

					labelToSet->setPalette(labelPalette);
				} else if (args.at(i) == "--background-color") {
					next_arg = NEXT_ARG;
					QString backgroundColor = next_arg;
					if (backgroundColor.left(1) != "#") {
						backgroundColor = "#" + backgroundColor;
					}

					QColor* color = new QColor(0, 0, 0);
					color->setNamedColor(backgroundColor);

					QPalette labelPalette = labelToSet->palette();
					labelPalette.setColor(QPalette::Window, *color);

					labelToSet->setAutoFillBackground(true);
					labelToSet->setPalette(labelPalette);
				}
			}

			// text-info
			else if (lastWidgetId == "text-info") {
				if (args.at(i) == "--align") {
					next_arg = NEXT_ARG;
					QString alignment = next_arg;
					if (alignment == "left") {
						lastTextInfo->setAlignment(Qt::AlignLeft);
					} else if (alignment == "center") {
						lastTextInfo->setAlignment(Qt::AlignCenter);
					} else if (alignment == "right") {
						lastTextInfo->setAlignment(Qt::AlignRight);
					} else {
						qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
					}
				} else if (args.at(i) == "--bold") {
					lastTextInfo->setFontWeight(QFont::Bold);
				} else if (args.at(i) == "--italics") {
					lastTextInfo->setFontItalic(true);
				} else if (args.at(i) == "--underline") {
					lastTextInfo->setFontUnderline(true);
				} else if (args.at(i) == "--field-font-family" || args.at(i) == "--font-family") {
					next_arg = NEXT_ARG;
					lastTextInfo->setFontFamily(next_arg);
				} else if (args.at(i) == "--field-font-size" || args.at(i) == "--font-size") {
					next_arg = NEXT_ARG;
					double fontSize = next_arg.toDouble(&ok);
					if (ok && fontSize > 0) {
						lastTextInfo->setFontPointSize(fontSize);
					}
				} else if (args.at(i) == "--foreground-color") {
					next_arg = NEXT_ARG;
					QString foregroundColor = next_arg;
					if (foregroundColor.left(1) != "#") {
						foregroundColor = "#" + foregroundColor;
					}

					QColor color = QColor(0, 0, 0);
					color.setNamedColor(foregroundColor);
					lastTextInfo->setTextColor(color);
				} else if (args.at(i) == "--background-color") {
					next_arg = NEXT_ARG;
					QString backgroundColor = next_arg;
					if (backgroundColor.left(1) != "#") {
						backgroundColor = "#" + backgroundColor;
					}
					QColor color = QColor(0, 0, 0);
					color.setNamedColor(backgroundColor);
					lastTextInfo->setTextBackgroundColor(color);
				}
			}

			// list
			else if (lastWidgetId == "list" && args.at(i).contains("font-")) {
				QFont lastListFont = lastList->font();
				if (args.at(i).endsWith("font-family")) {
					next_arg = NEXT_ARG;
					lastListFont.setFamily(next_arg);
				} else {
					next_arg = NEXT_ARG;
					double fontSize = next_arg.toDouble(&ok);
					if (ok && fontSize > 0)
						lastListFont.setPointSizeF(fontSize);
				}
				lastList->setFont(lastListFont);
			}

			// qr-code
			else if (lastWidgetId == "qr-code") {
				if (args.at(i) == "--align") {
					next_arg = NEXT_ARG;
					QString alignment = next_arg;
					if (alignment == "left") {
						lastQRCodeContainer->setAlignment(Qt::AlignLeft);
					} else if (alignment == "center") {
						lastQRCodeContainer->setAlignment(Qt::AlignCenter);
					} else if (alignment == "right") {
						lastQRCodeContainer->setAlignment(Qt::AlignRight);
					} else {
						qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
					}
				}
			}

			// else
			else {
				WARN_UNKNOWN_ARG("--add-text");
			}
		}

		/******************************
         * text-info
         ******************************/

		// --font
		else if (args.at(i) == "--font") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "text-info") {
				lastTextInfo->setFont(QFont(next_arg));
			} else {
				WARN_UNKNOWN_ARG("--add-text-info");
			}
		}

		// --html
		else if (args.at(i) == "--html") {
			if (lastWidgetId == "text-info") {
				lastTextInfo->setProperty("guid_text_format", "html");
			} else {
				WARN_UNKNOWN_ARG("--add-text-info");
			}
		}

		// --plain
		else if (args.at(i) == "--plain") {
			if (lastWidgetId == "text-info") {
				lastTextInfo->setProperty("guid_text_format", "plain");
			} else {
				WARN_UNKNOWN_ARG("--add-text-info");
			}
		}

		// --newline-separator
		else if (args.at(i) == "--newline-separator") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "text-info") {
				lastTextInfo->setProperty("guid_text_info_nsep", next_arg);
			} else {
				WARN_UNKNOWN_ARG("--add-text-info");
			}
		}

		/******************************
         * text-browser || text-info
         ******************************/

		// --url
		else if (args.at(i) == "--url") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "text-browser") {
				lastTextBrowser->setProperty("guid_text_filename", next_arg);
				lastTextBrowser->setProperty("guid_text_is_url", true);
			} else if (lastWidgetId == "text-info") {
				lastTextInfo->setProperty("guid_text_filename", next_arg);
				lastTextInfo->setProperty("guid_text_is_url", true);
			} else {
				WARN_UNKNOWN_ARG("--text-info");
			}
		}

		// --curl-path
		else if (args.at(i) == "--curl-path") {
			next_arg = NEXT_ARG;
			if (lastWidgetId == "text-browser")
				lastTextBrowser->setProperty("guid_text_curl_path", next_arg);
			else if (lastWidgetId == "text-info")
				lastTextInfo->setProperty("guid_text_curl_path", next_arg);
			else
				WARN_UNKNOWN_ARG("--text-info");
		}

		/******************************
         * text-browser || text-info || file-sel
         ******************************/

		// --filename
		else if (args.at(i) == "--filename") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (lastWidgetId == "text-browser") {
				lastTextBrowser->setProperty("guid_text_filename", next_arg);
			} else if (lastWidgetId == "text-info") {
				lastTextInfo->setProperty("guid_text_filename", next_arg);
				if (ws.monitorFile) {
					lastTextInfo->setProperty("guid_text_monitor_file", true);
					if (QFile::exists(next_arg)) {
						textInfoWatcher->addPath(next_arg);
						connect(textInfoWatcher, SIGNAL(fileChanged(QString)),
						    this, SLOT(updateTextInfo(QString)), Qt::UniqueConnection);
					}
				}
			} else if (lastWidgetId == "file-sel") {
				QString lastFileSelPath = next_arg;
				if (lastFileSelPath.endsWith("/."))
					lastFileSel->setDirectory(lastFileSelPath);
				else
					lastFileSel->selectFile(lastFileSelPath);
			} else {
				WARN_UNKNOWN_ARG("--text-info");
			}
		}

		/********************************************************************************
         * DIALOG SETTINGS
         ********************************************************************************/

		// --win-min-button
		else if (args.at(i) == "--win-min-button") {
			dlgFlags = dlg->windowFlags();
			dlgFlags |= Qt::WindowMinimizeButtonHint;
			dlg->setWindowFlags(dlgFlags);
		}

		// --win-max-button
		else if (args.at(i) == "--win-max-button") {
			dlgFlags = dlg->windowFlags();
			dlgFlags |= Qt::WindowMaximizeButtonHint;
			dlg->setWindowFlags(dlgFlags);
		}

		// --action-after-ok-click
		else if (args.at(i) == "--action-after-ok-click") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			m_okCommand = ws.command;
			m_okCommandToFooter = ws.commandToFooter;
			m_okKeepOpen = ws.keepOpen;
			m_okValuesToFooter = ws.valuesToFooter;

			if (m_okCommand.isEmpty())
				m_okCommandToFooter = false;
			else if (!m_okCommand.contains("GUID_VALUES"))
				m_okCommand += "<>GUID_VALUES";

			if (m_okCommandToFooter)
				m_okValuesToFooter = false;

			if (!m_okKeepOpen) {
				m_okCommandToFooter = false;
				m_okValuesToFooter = false;
			}
		}

		// --loading-indicator
		else if (args.at(i) == "--loading-indicator") {
			next_arg = NEXT_ARG;
			if (QFile::exists(next_arg) && !loadingIndicatorWatcher) {
				loadingIndicatorWatcher = new QFileSystemWatcher(dlg);
				loadingIndicatorWatcher->addPath(next_arg);
				connect(loadingIndicatorWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateLoadingIndicator(QString)), Qt::UniqueConnection);
			}
		}

		// --no-cancel
		else if (args.at(i) == "--no-cancel") {
			noCancelButton = true;
		}

		// --scroll
		else if (args.at(i) == "--scroll") {
			formsSettings.scroll = true;
		}

		// --close-to-systray
		else if (args.at(i) == "--close-to-systray") {
			m_closeToSysTray = true;
		}

		// --systray-icon
		else if (args.at(i) == "--systray-icon") {
			next_arg = NEXT_ARG;
			sysTrayIconPath = next_arg;
		}

		// --footer-name
		else if (args.at(i) == "--footer-name") {
			next_arg = NEXT_ARG;
			footer->setTitle(next_arg);
		}

		// --footer-font-family
		else if (args.at(i) == "--footer-font-family") {
			next_arg = NEXT_ARG;
			QFont footerFont = footer->font();
			footerFont.setFamily(next_arg);
			footer->setFont(footerFont);
		}

		// --footer-font-size
		else if (args.at(i) == "--footer-font-size") {
			next_arg = NEXT_ARG;
			double fontSize = next_arg.toDouble(&ok);
			if (ok && fontSize > 0) {
				QFont footerFont = footer->font();
				footerFont.setPointSizeF(fontSize);
				footer->setFont(footerFont);
			}
		}

		// --footer-entries
		else if (args.at(i) == "--footer-entries") {
			next_arg = NEXT_ARG;
			int nbFooterEntries = next_arg.toInt(&ok);
			if (ok && nbFooterEntries > 0)
				footer->setProperty("guid_footer_nb_entries", nbFooterEntries);
		}

		// --footer-from-file
		else if (args.at(i) == "--footer-from-file") {
			next_arg = NEXT_ARG;
			SET_WIDGET_SETTINGS(next_arg)

			if (QFile::exists(next_arg)) {
				footer->setProperty("guid_footer_file_path", next_arg);
				updateFooterContentFromFile(footer, next_arg);

				if (ws.monitorFile) {
					footer->setProperty("guid_footer_monitor_file", true);
					footerWatcher->addPath(next_arg);
					connect(footerWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateFooter(QString)), Qt::UniqueConnection);
				}
			}
		}

		// --forms-date-format
		else if (args.at(i) == "--forms-date-format") {
			next_arg = NEXT_ARG;
			dlg->setProperty("guid_date_format", next_arg);
		}

		// --forms-align
		else if (args.at(i) == "--forms-align") {
			next_arg = NEXT_ARG;
			QString alignment = next_arg;
			if (alignment == "left") {
				fl->setLabelAlignment(Qt::AlignLeft);
			} else if (alignment == "center") {
				fl->setLabelAlignment(Qt::AlignCenter);
			} else if (alignment == "right") {
				fl->setLabelAlignment(Qt::AlignRight);
			} else {
				qOutErr << m_prefixErr + "argument --forms-align: unknown value" << alignment << Qt::endl;
			}
		}

		// --separator
		else if (args.at(i) == "--separator") {
			next_arg = NEXT_ARG;
			dlg->setProperty("guid_separator", next_arg);
		}

		// --list-column-separator
		else if (args.at(i) == "--list-column-separator") {
			next_arg = NEXT_ARG;
			dlg->setProperty("guid_list_column_separator", next_arg);
		}

		// --list-row-separator
		else if (args.at(i) == "--list-row-separator") {
			next_arg = NEXT_ARG;
			dlg->setProperty("guid_list_row_separator", next_arg);
		}

		// --comment
		else if (args.at(i) == "--comment") {
			next_arg = NEXT_ARG;
		}

		// else
		else {
			WARN_UNKNOWN_ARG("--forms");
		}

		lastComboGList = GList();
	}

	SWITCH_FORM_WIDGET(lastWidgetId)
	if (!lastGroupName.isEmpty())
		setGroup(lastGroup, fl, lastGroupLabel, lastGroupName);
	if (!lastTabName.isEmpty())
		setTabBar(lastTabBar, fl, lastTabBarLabel, lastTabName, lastTabIndex);
	buildFormsList(&lastList, lastListGList, lastListColumns, lastListHeader, lastListFlags, lastListHeight);

	if (formLabelInBold) {
		QFont mainLabelFont = formLabel->font();
		mainLabelFont.setBold(true);
		formLabel->setFont(mainLabelFont);
	}

	if (formsSettings.hasLabel && formsSettings.hasHeader) {
		formLabel->setContentsMargins(wPadding, wPadding, wPadding, wSpacing);
	}

	// Done before adding dialog buttons to keep them at the end of the tab order.
	FormScrollArea* scrollArea = nullptr;
	if (formsSettings.scroll) {
		int formIndex = tll->indexOf(fl);
		tll->removeItem(fl);
		fl->setContentsMargins(wPadding, wPadding, wPadding, 0);
		scrollArea = new FormScrollArea(fl, dlg);
		tll->insertWidget(formIndex, scrollArea, 1);
		tll->insertSpacing(formIndex + 1, wPadding);
	}

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	btns->setContentsMargins(wPadding, 0, wPadding, wPadding);

	if (loadingIndicatorWatcher) {
		tll->removeWidget(btns);
		btns->setContentsMargins(0, 0, 0, 0);

		QLabel* loadingIndicator = new QLabel(dlg);
		loadingIndicator->setObjectName("dialogLoadingIndicator");
		loadingIndicator->setVisible(false);
		QLabel* loadingIndicatorText = new QLabel(dlg);
		loadingIndicatorText->setObjectName("dialogLoadingIndicatorText");
		loadingIndicatorText->setVisible(false);

		QHBoxLayout* btnsLayout = new QHBoxLayout();
		btnsLayout->setContentsMargins(wPadding, 0, wPadding, wPadding);
		btnsLayout->setSpacing(wMargin);
		btnsLayout->addWidget(loadingIndicator);
		btnsLayout->addWidget(loadingIndicatorText);
		btnsLayout->addStretch();
		btnsLayout->addWidget(btns);
		tll->addLayout(btnsLayout);

		updateLoadingIndicatorContent(dlg, loadingIndicatorWatcher->files().at(0));
	}

	if (statusBar)
		tll->addWidget(statusBar);

	foreach (QTabWidget* tabBar, dlg->findChildren<QTabWidget*>()) {
		if (tabBar->currentWidget())
			updateOkButton(dlg, tabBar->currentWidget());
	}

	if (noCancelButton)
		btns->button(QDialogButtonBox::Cancel)->hide();

	if (!sysTrayIconPath.isEmpty() && QSystemTrayIcon::isSystemTrayAvailable()) {
		// System tray icon
		QSystemTrayIcon* sysTrayIcon = new QSystemTrayIcon(dlg);
		m_sysTray = sysTrayIcon;
		QIcon iconToSet(sysTrayIconPath);
		sysTrayIcon->setIcon(iconToSet);
		sysTrayIcon->setVisible(true);

		// Menu

		QMenu* sysTrayMenu = new QMenu();
		sysTrayIcon->setContextMenu(sysTrayMenu);
		QIcon menuActionIcon;

		QAction* actionSysTrayMinimize = new QAction(tr("Minimize"), sysTrayIcon);
		actionSysTrayMinimize->setProperty("guid_systray_menu_action", "Minimize");
		menuActionIcon = QApplication::style()->standardIcon(QStyle::SP_TitleBarMinButton);
		actionSysTrayMinimize->setIcon(menuActionIcon);
		connect(actionSysTrayMinimize, SIGNAL(triggered()), this, SLOT(minimizeDialog()));
		sysTrayMenu->addAction(actionSysTrayMinimize);

		QAction* actionSysTrayShow = new QAction(tr("Show"), sysTrayIcon);
		actionSysTrayShow->setProperty("guid_systray_menu_action", "Show");
		menuActionIcon = QApplication::style()->standardIcon(QStyle::SP_TitleBarMaxButton);
		actionSysTrayShow->setIcon(menuActionIcon);
		connect(actionSysTrayShow, SIGNAL(triggered()), this, SLOT(showDialog()));
		sysTrayMenu->addAction(actionSysTrayShow);

		sysTrayMenu->addSeparator();

		QAction* actionSysTrayQuit = new QAction(tr("Quit"), sysTrayIcon);
		actionSysTrayQuit->setProperty("guid_systray_menu_action", "Quit");
		menuActionIcon = QApplication::style()->standardIcon(QStyle::SP_DialogCloseButton);
		actionSysTrayQuit->setIcon(menuActionIcon);
		//connect(actionSysTrayQuit, SIGNAL(triggered()), qApp, SLOT(quit()));
		connect(actionSysTrayQuit, SIGNAL(triggered()), this, SLOT(quitDialog()));
		sysTrayMenu->addAction(actionSysTrayQuit);

		connect(sysTrayIcon, SIGNAL(activated(QSystemTrayIcon::ActivationReason)),
		    this, SLOT(showSysTrayMenu(QSystemTrayIcon::ActivationReason)));

		sysTrayIcon->show();
	}

	int screenWidth = getScreenSize().width();
	if (m_size.width() > 0)
		reduceComboBoxes(dlg, m_size.width(), true);
	if (screenWidth > 0)
		reduceComboBoxes(dlg, screenWidth, false);

	if (scrollArea) {
		QSize maxSize = getScreenSize();
		maxSize.rheight() -= dlg->style()->pixelMetric(QStyle::PM_TitleBarHeight);
		if (m_size.height() > 0)
			maxSize.setHeight(m_size.height());

		// The width is set first because the height of wrapped texts depends on it.
		int width = m_size.width() > 0 ? m_size.width() : qMin(tll->totalSizeHint().width(), maxSize.width());
		width = qMax(width, tll->totalMinimumSize().width());
		int height = tll->hasHeightForWidth() ? tll->totalHeightForWidth(width) : tll->totalSizeHint().height();
		height += scrollArea->contentHeight(width) - scrollArea->sizeHint().height();
		m_size = QSize(width, qMin(height, maxSize.height()));
	}

	SHOW_DIALOG

	return 0;
}

char Guid::showImage(const QStringList& args) {
	NEW_DIALOG

	if (m_padding < 0)
		tll->setContentsMargins(0, 0, 0, 0);

	QString filename;
	QString closingFile;
	bool animated = false;

	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--filename") {
			filename = NEXT_ARG;
		} else if (args.at(i) == "--closing-file") {
			closingFile = NEXT_ARG;
		} else if (args.at(i) == "--animated") {
			animated = true;
		} else {
			WARN_UNKNOWN_ARG("--image")
		}
	}

	if (!QFile::exists(closingFile) && !m_hasTimeout)
		return !error("--closing-file (path to an existing file) or --timeout must be specified in order to be able to close the dialog");

	QSize imageSize = QImageReader(filename).size();
	if (imageSize.isEmpty())
		return !error("--filename must be followed by the path to an image");

	// Proportions are kept.
	if (m_size.width() > 0 && m_size.height() > 0)
		imageSize.scale(m_size, Qt::KeepAspectRatio);
	else if (m_size.width() > 0)
		imageSize.scale(m_size.width(), QWIDGETSIZE_MAX, Qt::KeepAspectRatio);
	else if (m_size.height() > 0)
		imageSize.scale(QWIDGETSIZE_MAX, m_size.height(), Qt::KeepAspectRatio);
	m_size = QSize();

	QLabel* image = new QLabel(dlg);
	if (animated) {
		QMovie* movie = new QMovie(filename, QByteArray(), image);
		movie->setScaledSize(imageSize);
		image->setMovie(movie);
		movie->start();
	} else {
		image->setPixmap(QPixmap(filename).scaled(imageSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	}
	tll->addWidget(image);

	image->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(image, SIGNAL(customContextMenuRequested(const QPoint&)), SLOT(imageMenu(const QPoint&)));

	if (QFile::exists(closingFile)) {
		QFileSystemWatcher* closingFileWatcher = new QFileSystemWatcher(dlg);
		closingFileWatcher->addPath(closingFile);
		connect(closingFileWatcher, SIGNAL(fileChanged(QString)), this, SLOT(quitDialog()));
	}

	dlg->setWindowFlags(dlg->windowFlags() | Qt::FramelessWindowHint);
	SHOW_DIALOG
	return 0;
}

char Guid::showList(const QStringList& args) {
	QOUT_ERR
	NEW_DIALOG

	QLabel* lbl;
	tll->addWidget(lbl = new QLabel(dlg));

	QTreeWidget* tw;
	tll->addWidget(tw = new QTreeWidget(dlg));
	tw->setSelectionBehavior(QAbstractItemView::SelectRows);
	tw->setSelectionMode(QAbstractItemView::SingleSelection);
	tw->setRootIsDecorated(false);
	tw->setAllColumnsShowFocus(true);
	tw->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
	tw->header()->setStretchLastSection(true);
	tw->setProperty("guid_list_print_column", "1");
	tw->setProperty("guid_list_add_value", "");

	bool editable(false), exclusive(false), checkable(false), icons(false), ok, needFilter(true);
	QString selectionType;
	int heightToSet = -1;
	QStringList columns;
	GList list = GList();
	QList<int> hiddenCols;
	dlg->setProperty("guid_separator", "|");
	dlg->setProperty("guid_list_column_separator", ",");
	QFileSystemWatcher* listWatcher = new QFileSystemWatcher(dlg);

	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text")
			lbl->setText(labelText(NEXT_ARG));
		else if (args.at(i) == "--align") {
			if (lbl) {
				QString alignment = NEXT_ARG;
				if (alignment == "left")
					lbl->setAlignment(Qt::AlignLeft);
				else if (alignment == "center")
					lbl->setAlignment(Qt::AlignCenter);
				else if (alignment == "right")
					lbl->setAlignment(Qt::AlignRight);
				else
					qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
			} else
				WARN_UNKNOWN_ARG("--text");
		} else if (args.at(i) == "--multiple") {
			tw->setSelectionMode(QAbstractItemView::ExtendedSelection);
		} else if (args.at(i) == "--no-selection") {
			tw->setSelectionMode(QAbstractItemView::NoSelection);
			tw->setFocusPolicy(Qt::NoFocus);
		} else if (args.at(i) == "--column") {
			columns << NEXT_ARG;
		} else if (args.at(i) == "--editable")
			editable = true;
		else if (args.at(i) == "--hide-header")
			tw->setHeaderHidden(true);
		else if (args.at(i) == "--separator")
			dlg->setProperty("guid_separator", NEXT_ARG);
		else if (args.at(i) == "--list-column-separator")
			dlg->setProperty("guid_list_column_separator", NEXT_ARG);
		else if (args.at(i) == "--hide-column") {
			int v = NEXT_ARG.toInt(&ok);
			if (ok)
				hiddenCols << v - 1;
		} else if (args.at(i) == "--print-column") {
			tw->setProperty("guid_list_print_column", NEXT_ARG.toLower());
		} else if (args.at(i) == "--checklist") {
			tw->setSelectionMode(QAbstractItemView::NoSelection);
			tw->setAllColumnsShowFocus(false);
			selectionType = "checklist";
			checkable = true;
		} else if (args.at(i) == "--radiolist") {
			tw->setSelectionMode(QAbstractItemView::NoSelection);
			tw->setAllColumnsShowFocus(false);
			selectionType = "radiolist";
			checkable = true;
			exclusive = true;
		} else if (args.at(i) == "--imagelist") {
			icons = true;
		} else if (args.at(i) == "--mid-search") {
			if (needFilter) {
				needFilter = false;
				QLineEdit* filter;
				tll->addWidget(filter = new QLineEdit(dlg));
				filter->setPlaceholderText(tr("Filter"));
				connect(filter, &QLineEdit::textChanged, this, [=](const QString& match) {
					for (int i = 0; i < tw->topLevelItemCount(); ++i)
						tw->topLevelItem(i)->setHidden(!tw->topLevelItem(i)->text(0).contains(match, Qt::CaseInsensitive));
				});
			}
		} else if (args.at(i) == "--field-height") {
			heightToSet = NEXT_ARG.toInt(&ok);
			if (!ok)
				heightToSet = -1;
		} else if (args.at(i) == "--list-values-from-file") {
			list = listValuesFromFile(NEXT_ARG);

			tw->setProperty("guid_list_add_value", list.addValue);
			tw->setProperty("guid_file_sep", list.fileSep);
			tw->setProperty("guid_file_path", list.filePath);
			tw->setProperty("guid_monitor_file", list.monitorFile);

			if (QFile::exists(list.filePath)) {
				listWatcher->addPath(list.filePath);
				connect(listWatcher, SIGNAL(fileChanged(QString)), this, SLOT(updateList(QString)), Qt::UniqueConnection);
			}
		} else if (args.at(i) == "--print-values") {
			tw->setProperty("guid_list_print_values_mode", NEXT_ARG.toLower());
		} else if (args.at(i) != "--list") {
			list.val << args.at(i);
		}
	}
	if (list.val.isEmpty())
		listenToStdIn();

	tw->setProperty("guid_list_selection_type", selectionType);
	tw->setProperty("guid_list_flags", int(editable | checkable << 1 | icons << 2));

	int columnCount = qMax(columns.count(), 1);
	tw->setColumnCount(columnCount);
	tw->setHeaderLabels(columns);
	tw->setStyleSheet(QTREEWIDGET_STYLE);
	foreach (const int& i, hiddenCols)
		tw->setColumnHidden(i, true);

	list.val = addColumnToListValues(list.val, list.addValue, columnCount);
	addItems(tw, list.val, editable, checkable, icons);

	if (exclusive) {
		connect(tw, SIGNAL(itemChanged(QTreeWidgetItem*, int)), SLOT(toggleItems(QTreeWidgetItem*, int)));
	}
	for (int i = 0; i < columns.count(); ++i)
		tw->resizeColumnToContents(i);

	if (!selectionType.isEmpty())
		tw->header()->setSectionResizeMode(0, QHeaderView::Fixed);

	if (heightToSet >= 0 && heightToSet < getQTreeWidgetSize(&tw).height())
		tw->setMaximumHeight(heightToSet);

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	SHOW_DIALOG
	return 0;
}

char Guid::showMessage(const QStringList& args, char type) {
	QOUT_ERR

	QMessageBox* dlg = new QMessageBox;
	dlg->setStandardButtons((type == 'q') ? QMessageBox::Yes | QMessageBox::No : QMessageBox::Ok);
	dlg->setDefaultButton(QMessageBox::Ok);

	bool wrap = true, html = true;
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text")
			dlg->setText(html ? labelText(NEXT_ARG) : NEXT_ARG);
		else if (args.at(i) == "--icon-name")
			dlg->setIconPixmap(QIcon(NEXT_ARG).pixmap(64));
		else if (args.at(i) == "--no-wrap")
			wrap = false;
		else if (args.at(i) == "--ellipsize")
			wrap = true;
		else if (args.at(i) == "--no-markup")
			html = false;
		else if (args.at(i) == "--default-cancel")
			dlg->setDefaultButton((type == 'q') ? QMessageBox::No : QMessageBox::Cancel);
		else if (args.at(i) == "--selectable-labels")
			m_selectableLabel = true;
		else if (args.at(i).startsWith("--") && args.at(i) != "--info" && args.at(i) != "--question" && args.at(i) != "--warning" && args.at(i) != "--error")
			qOutErr << m_prefixErr + "unspecific argument" << args.at(i) << Qt::endl;
	}
	if (QLabel* l = dlg->findChild<QLabel*>("qt_msgbox_label")) {
		l->setWordWrap(wrap);
		l->setTextFormat(html ? Qt::RichText : Qt::PlainText);
		if (m_selectableLabel)
			l->setTextInteractionFlags(l->textInteractionFlags() | Qt::TextSelectableByMouse);
	}
	if (dlg->iconPixmap().isNull())
		dlg->setIcon(type == 'w' ? QMessageBox::Warning : (type == 'q' ? QMessageBox::Question : (type == 'e' ? QMessageBox::Critical : QMessageBox::Information)));
	SHOW_DIALOG
	return 0;
}

char Guid::showNotification(const QStringList& args) {
	QString message;
	bool listening(false);
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text") {
			message = NEXT_ARG;
		} else if (args.at(i) == "--listen") {
			listening = true;
			listenToStdIn();
		} else if (args.at(i) == "--hint") {
			m_notificationHints = NEXT_ARG;
		} else if (args.at(i) == "--selectable-labels") {
			m_selectableLabel = true;
		} else {
			WARN_UNKNOWN_ARG("--notification")
		}
	}
	if (!message.isEmpty())
		notify(message, listening);
	if (!(listening || m_dialog))
		QMetaObject::invokeMethod(this, "exitGuid", Qt::QueuedConnection);
	return 0;
}

char Guid::showPassword(const QStringList& args) {
	NEW_DIALOG

	QLineEdit *username(NULL), *password(NULL);
	QString prompt = tr("Enter password");
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--username") {
			if (!username) {
				tll->addWidget(new QLabel(tr("Enter username"), dlg));
				tll->addWidget(username = new QLineEdit(dlg));
				username->setObjectName("guid_username");
			}
		} else if (args.at(i) == "--prompt") {
			prompt = NEXT_ARG;
		} else {
			WARN_UNKNOWN_ARG("--password")
		}
	}

	tll->addWidget(new QLabel(prompt, dlg));
	tll->addWidget(password = new QLineEdit(dlg));
	password->setObjectName("guid_password");
	password->setEchoMode(QLineEdit::Password);

	InputGuard::watch(password);

	if (username)
		username->setFocus(Qt::OtherFocusReason);
	else
		password->setFocus(Qt::OtherFocusReason);

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	SHOW_DIALOG
	return 0;
}

char Guid::showProgress(const QStringList& args) {
	QProgressDialog* dlg = new QProgressDialog;
	dlg->setRange(0, 101);
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text")
			dlg->setLabelText(labelText(NEXT_ARG));
		else if (args.at(i) == "--percentage")
			dlg->setValue(NEXT_ARG.toUInt());
		else if (args.at(i) == "--pulsate")
			dlg->setRange(0, 0);
		else if (args.at(i) == "--auto-close")
			dlg->setProperty("guid_autoclose", true);
		else if (args.at(i) == "--auto-kill")
			dlg->setProperty("guid_autokill_parent", true);
		else if (args.at(i) == "--no-cancel") {
			if (QPushButton* btn = dlg->findChild<QPushButton*>())
				btn->hide();
		} else if (args.at(i) == "--time-remaining") {
			dlg->setProperty("guid_eta", true);
		} else {
			WARN_UNKNOWN_ARG("--progress")
		}
	}

	listenToStdIn();
	if (dlg->maximum() == 0) { // pulsate, quit as stdin closes
		connect(gs_stdin, SIGNAL(aboutToClose()), this, SLOT(finishProgress()));
	}

	if (!m_cancel.isNull())
		dlg->setCancelButtonText(m_cancel);
	connect(dlg, SIGNAL(canceled()), dlg, SLOT(reject()));
	SHOW_DIALOG
	return 0;
}

char Guid::showScale(const QStringList& args) {
	QOUT_ERR
	NEW_DIALOG

	QHBoxLayout* hl = new QHBoxLayout;
	QLabel *lbl, *val;
	QSlider* sld;

	tll->addWidget(lbl = new QLabel("Enter a value", dlg));
	tll->addLayout(hl);
	hl->addWidget(sld = new QSlider(Qt::Horizontal, dlg));
	hl->addWidget(val = new QLabel(dlg));
	connect(sld, SIGNAL(valueChanged(int)), val, SLOT(setNum(int)));

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

	sld->setRange(0, 100);
	val->setNum(0);

	bool ok;
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--text")
			lbl->setText(labelText(NEXT_ARG));
		else if (args.at(i) == "--align") {
			if (lbl) {
				QString alignment = NEXT_ARG;
				if (alignment == "left")
					lbl->setAlignment(Qt::AlignLeft);
				else if (alignment == "center")
					lbl->setAlignment(Qt::AlignCenter);
				else if (alignment == "right")
					lbl->setAlignment(Qt::AlignRight);
				else
					qOutErr << m_prefixErr + "argument --align: unknown value" << alignment << Qt::endl;
			} else
				WARN_UNKNOWN_ARG("--text");
		} else if (args.at(i) == "--value")
			sld->setValue(NEXT_ARG.toInt());
		else if (args.at(i) == "--min-value") {
			int v = NEXT_ARG.toInt(&ok);
			if (ok)
				sld->setMinimum(v);
		} else if (args.at(i) == "--max-value") {
			int v = NEXT_ARG.toInt(&ok);
			if (ok)
				sld->setMaximum(v);
		} else if (args.at(i) == "--step") {
			int u = NEXT_ARG.toInt(&ok);
			if (ok)
				sld->setSingleStep(u);
		} else if (args.at(i) == "--print-partial") {
			connect(sld, SIGNAL(valueChanged(int)), SLOT(printInteger(int)));
		} else if (args.at(i) == "--hide-value") {
			val->hide();
		} else {
			WARN_UNKNOWN_ARG("--scale")
		}
	}
	SHOW_DIALOG
	return 0;
}

char Guid::showText(const QStringList& args) {
	NEW_DIALOG

	QTextBrowser* te;
	tll->addWidget(te = new QTextBrowser(dlg));
	te->setReadOnly(true);
	te->setOpenExternalLinks(true);
	QCheckBox* cb(NULL);

	QString filename;
	QString curlPath;
	bool html(false), plain(false), onlyMarkup(false), url(false);
	for (int i = 0; i < args.count(); ++i) {
		if (args.at(i) == "--filename") {
			filename = NEXT_ARG;
		} else if (args.at(i) == "--url") {
			filename = NEXT_ARG;
			url = true;
		} else if (args.at(i) == "--curl-path") {
			curlPath = NEXT_ARG;
		} else if (args.at(i) == "--editable") {
			te->setReadOnly(false);
		} else if (args.at(i) == "--font") {
			te->setFont(QFont(NEXT_ARG));
		} else if (args.at(i) == "--checkbox") {
			tll->addWidget(cb = new QCheckBox(NEXT_ARG, dlg));
		} else if (args.at(i) == "--auto-scroll") {
			te->setProperty("guid_autoscroll", true);
		} else if (args.at(i) == "--html") {
			html = true;
			te->setProperty("guid_html", true);
		} else if (args.at(i) == "--plain") {
			plain = true;
			te->setAcceptRichText(false);
		} else if (args.at(i) == "--no-interaction") {
			onlyMarkup = true;
		} else {
			WARN_UNKNOWN_ARG("--text-info");
		}
	}

	if (curlPath.isEmpty())
		curlPath = "curl";

	if (html) {
		te->setReadOnly(true);
		te->setTextInteractionFlags(onlyMarkup ? Qt::TextSelectableByMouse : Qt::TextBrowserInteraction);
	}
	if (te->isReadOnly()) {
		QPalette pal = te->viewport()->palette();
		for (int i = 0; i < 3; ++i) { // Disabled, Active, Inactive, Normal
			QPalette::ColorGroup cg = (QPalette::ColorGroup) i;
			pal.setColor(cg, QPalette::Base, pal.color(cg, QPalette::Window));
			pal.setColor(cg, QPalette::Text, pal.color(cg, QPalette::WindowText));
		}
		te->viewport()->setPalette(pal);
		te->viewport()->setAutoFillBackground(false);
		te->setFrameStyle(QFrame::NoFrame);
	}

	if (filename.isNull()) {
		listenToStdIn();
	} else if (url) {
		QProcess* curl = new QProcess;
		connect(curl, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [=]() {
			te->setText(QString::fromLocal8Bit(curl->readAllStandardOutput()));
			delete curl;
		});
		curl->start(curlPath, QStringList() << "-L" << "-s" << filename);
	} else {
		QFile file(filename);
		QTextCodec::setCodecForLocale(QTextCodec::codecForName("UTF-8"));

		if (file.open(QIODevice::ReadOnly)) {
			if (html)
				te->setHtml(QString::fromLocal8Bit(file.readAll()));
			else if (plain)
				te->setPlainText(QString::fromLocal8Bit(file.readAll()));
			else
				te->setText(QString::fromLocal8Bit(file.readAll()));
			file.close();
		}
	}

	FINISH_DIALOG(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

	if (cb) {
		QPushButton* btn = btns->button(QDialogButtonBox::Ok);
		btn->setEnabled(false);
		connect(cb, SIGNAL(toggled(bool)), btn, SLOT(setEnabled(bool)));
	}

	SHOW_DIALOG
	return 0;
}

// End of "private (2 of 2): show dialogs"

/******************************************************************************
 * main
 ******************************************************************************/

int main(int argc, char** argv) {
	if (argc < 2) {
		Guid::printHelp();
		return 1;
	}

	for (int i = 1; i < argc; ++i) {
		const QString arg(argv[i]);

		if (arg == "--about") {
			QTextStream(stdout)
			    << "guid version " << APP_VERSION << "\n"
			    << "Create advanced cross-platform GUI dialogs from the command line.\n"
			    << "Visit https://github.com/jpfleury/guid for more information.\n";
			return 0;
		}

		if (arg == "-h" || arg.startsWith("--help")) {
			Guid::printHelp(arg.mid(7)); // "--help-"
			return 0;
		}

		if (arg == "--short-version") {
			QTextStream(stdout) << APP_VERSION << "\n";
			return 0;
		}

		if (arg == "--version") {
			QTextStream(stdout) << "guid version " << APP_VERSION << "\n";
			return 0;
		}
	}

	QFont appFont("Sans-serif", 12);
	QApplication::setFont(appFont);
	foreach (QWidget* widget, QApplication::allWidgets()) {
		widget->setFont(appFont);
		widget->update();
	}

	Guid d(argc, argv);

	return d.exec();
}

// End of "main"

// vim:set noet sw=4 ts=4