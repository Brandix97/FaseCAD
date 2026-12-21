/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef QETSETTINGS_H
#define QETSETTINGS_H

#include <Qt>
#include <QColor>
#include <QStringList>

/**
 *Interface to use QSettings in QElectroTech
 *Prefer use this namespace instead of directly QSettings
 *It's notably useful when some QSettings value are used in
 *different part of QElectroTech source code
 */
namespace QetSettings
{
	void setHdpiScaleFactorRoundingPolicy(const QString &policy_str);
	void setHdpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy policy);
	Qt::HighDpiScaleFactorRoundingPolicy hdpiScaleFactorRoundingPolicy(
			Qt::HighDpiScaleFactorRoundingPolicy default_policy = Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

		// Size of the whole interface, in percent of what the system
		// scale gives (100 = as the system says), applied at the next
		// launch (Brandon, 2026-12-21)
	int interfaceScale();
	void setInterfaceScale(int percent);

	bool scriptingEnabled();
	void setScriptingEnabled(bool enabled);
	bool scriptingForcedByEnvironment();
	bool qetdbEnabled();
	void setQetdbEnabled(bool enabled);
	bool workingCopyRecovery();
	void setWorkingCopyRecovery(bool enabled);
	bool liveAssistantEnabled();
	void setLiveAssistantEnabled(bool enabled);
	bool liveSkipStartWarning();
	void setLiveSkipStartWarning(bool skip);
	bool liveAskFirst();
	void setLiveAskFirst(bool ask);

		// Whether labels differing only in letter case (K1, k1) are distinct
		// for the duplicate check.
	bool duplicateLabelsCaseSensitive();
	void setDuplicateLabelsCaseSensitive(bool sensitive);

	/**
		@brief Free-text drawing conventions for this installation (grid,
		flow direction, routing, tagging, grouping, ...), written once by
		the user and read by every AI assistant that connects -- live or
		headless -- through qet-assistant.json and qet.houseStyle().
		Empty when never set.
	*/
	QString houseStyle();
	void setHouseStyle(const QString &text);

	/**
		@brief The sheet (folio) background the diagram editors draw.

		Both halves are needed, not just the colour: with custom == false
		the sheet follows the system ("Couleur systeme") and the views are
		free to invert the lightness on a dark palette, while the very same
		#ffffff with custom == true is an explicit "always white" that
		must not be inverted. Storing only the colour would collapse the
		two on the next start.
	*/
	struct SheetBackground
	{
		QColor color;
		bool custom = false;
		/// Yellow symbols and red conductors on the sheet instead of one
		/// light ink (PaletteGraphicsView::setColoredInk()).
		bool colored_ink = false;
	};

	SheetBackground sheetBackground();
	void setSheetBackground(const SheetBackground &background);

	QStringList sheetBackgroundRecentColors();
	void setSheetBackgroundRecentColors(const QStringList &colors);

	/// The colours of the whole interface, Settings > General > Theme.
	/// AsBefore leaves "Use system colors" and the application colour
	/// in charge, exactly as they always worked: it is the default, so
	/// nothing changes for whoever does not choose a theme.
	enum class Theme {
		AsBefore = 0,
		System = 1,
		Light = 2,
		Dark = 3
	};

	Theme theme();
	void setTheme(Theme theme);
	bool themeIsDark(Theme theme, bool system_is_dark);

	/// The commands of the diagram editor in tabs grouped by task
	/// (CommandTabs) instead of the classic toolbars. Off by default.
	bool commandTabs();
	void setCommandTabs(bool on);
		/// With the command tabs: the classic menu bar hidden too.
		/// Off by default, the menus stay.
	bool commandTabsHideMenuBar();
	void setCommandTabsHideMenuBar(bool hide);
}

#endif // QETSETTINGS_H
