/*
	Copyright 2026 The FaseCAD Team
	This file is part of FaseCAD.

	FaseCAD is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	FaseCAD is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with FaseCAD.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "projectversions.h"

#include "diagram.h"
#include "diagramcontext.h"
#include "qetapp.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetgraphicsitem/terminal.h"
#include "qetinformation.h"
#include "partsdb/partsdatabase.h"
#include "properties/projectlanguages.h"
#include "qetproject.h"
#include "titleblockproperties.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <QRegularExpression>
#include <QSet>
#include <QTranslator>

#include <memory>

namespace {
	bool isReport(const Element *element)
	{
		return element->linkType() == Element::NextReport
				|| element->linkType() == Element::PreviousReport;
	}

	QString nameOf(const Terminal *terminal)
	{
		const QString name = terminal->fullName().trimmed();
		return name.isEmpty() ? QStringLiteral("?") : name;
	}

		/// Lines a folio of the changes holds
	const int lines_per_sheet = 46;

		/// The fixed phrases of the sheets, as written in the source
	const char *const phrase_changes = QT_TRANSLATE_NOOP("ProjectVersions", "Changes from version %1 to version %2");
	const char *const phrase_none = QT_TRANSLATE_NOOP("ProjectVersions", "No device was added, removed or rewired.");
	const char *const phrase_added = QT_TRANSLATE_N_NOOP("ProjectVersions", "Devices added (%n)");
	const char *const phrase_removed = QT_TRANSLATE_N_NOOP("ProjectVersions", "Devices removed (%n)");
	const char *const phrase_rewired = QT_TRANSLATE_N_NOOP("ProjectVersions", "Wiring changed (%n)");
	const char *const phrase_title = QT_TRANSLATE_NOOP("ProjectVersions", "Changes of version %1");
	const char *const phrase_title_part = QT_TRANSLATE_NOOP("ProjectVersions", "Changes of version %1 (%2/%3)");
	const char *const phrases[] = {phrase_changes, phrase_none, phrase_added, phrase_removed,
								   phrase_rewired, phrase_title, phrase_title_part};

		/// The translator of FaseCAD for @p language, nullptr without one
	const QTranslator *translatorFor(const QString &language)
	{
		static QHash<QString, std::shared_ptr<QTranslator>> loaded;
		if (!loaded.contains(language)) {
			auto translator = std::make_shared<QTranslator>();
			if (!translator->load(QStringLiteral("qet_") + language, QETApp::languagesPath())
					&& !translator->load(QStringLiteral("qet_") + language.section(QLatin1Char('-'), 0, 0),
										 QETApp::languagesPath()))
				translator.reset();
			loaded.insert(language, translator);
		}
		return loaded.value(language).get();
	}

		/// @p key in @p language as it is written, %n and %1... still in it
	QString form(const char *key, const QString &language, int n = -1)
	{
		const QTranslator *translator = translatorFor(language);
		const QString text = translator ? translator->translate("ProjectVersions", key, nullptr, n) : QString();
		return text.isEmpty() ? QString::fromUtf8(key) : text;
	}

		/// @p key in @p language with its numbers: @p n for %n, @p args
		/// for %1, %2...
	QString phrase(const char *key, const QString &language, int n = -1, const QList<int> &args = {})
	{
		QString text;
		if (language.isEmpty()) {
			text = QCoreApplication::translate("ProjectVersions", key, nullptr, n);
		} else {
			text = form(key, language, n);
			if (n >= 0) text.replace(QStringLiteral("%n"), QString::number(n));
		}
		for (int value : args) text = text.arg(value);
		return text;
	}

		/// The description of a part, by its own text, in each language
	class PartTexts
	{
		public:
			PartTexts()
			{
				if (!PartsDatabase::isEnabled()) return;
				PartsDatabase database;
				if (!database.open(PartsDatabase::path())) return;
				for (const Part &part : database.parts()) {
					if (part.translations.isEmpty()) continue;
					const QString own = PartTranslations::text(part, QStringLiteral("description"), QString()).trimmed();
					if (!own.isEmpty() && !m_parts.contains(own)) m_parts.insert(own, part);
				}
			}
			QString translation(const QString &description, const QString &language) const
			{
				const auto found = m_parts.constFind(description.trimmed());
				if (found == m_parts.constEnd()) return QString();
				return PartTranslations::translation(*found, QStringLiteral("description"),
													 language.section(QLatin1Char('-'), 0, 0).toLower());
			}
		private:
			QHash<QString, Part> m_parts;
	};

		/// "  -K1   Contactor": a line of a device with its description
	const QRegularExpression &deviceLine()
	{
		static const QRegularExpression line(QStringLiteral("^  (\\S+)   (.+)$"));
		return line;
	}
}

bool ProjectVersions::History::operator==(const History &other) const
{
	if (versions.size() != other.versions.size() || last != other.last) {
		return false;
	}
	for (int i = 0 ; i < versions.size() ; ++i) {
		if (versions.at(i).number != other.versions.at(i).number
			|| versions.at(i).date != other.versions.at(i).date) {
			return false;
		}
	}
	return true;
}

ProjectVersions::Snapshot ProjectVersions::snapshot(QETProject *project)
{
	Snapshot devices;
	if (!project) {
		return devices;
	}
	for (Diagram *folio : project->diagrams())
	{
		if (folio->isCabinetFolio() || folio->isRoutingFolio() || folio->isCutoutFolio()) {
			continue;
		}
		folio->ensureLoaded();
		for (Element *element : folio->elements())
		{
			if (isReport(element)) {
				continue;
			}
			const QString label = element->actualLabel().trimmed();
			if (label.isEmpty()) {
				continue;
			}
			Device &device = devices[label];
			if (device.description.isEmpty()) {
				device.description = element->elementInformations()
						.value(QETInformation::ELMT_DESCRIPTION).toString().trimmed();
			}
			for (Terminal *terminal : element->terminals())
			{
				QSet<QString> joined;
				for (Conductor *conductor : terminal->conductors())
				{
					QSet<Conductor *> potential = conductor->relatedPotentialConductors(true);
					potential.insert(conductor);
					for (Conductor *wire : std::as_const(potential))
					{
						for (Terminal *end : {wire->terminal1, wire->terminal2})
						{
							if (!end || end == terminal) {
								continue;
							}
							Element *other = end->parentElement();
							if (!other || isReport(other)) {
								continue;
							}
							const QString other_label = other->actualLabel().trimmed();
							if (other_label.isEmpty()) {
								continue;
							}
							joined.insert(QStringLiteral("%1 → %2:%3")
										  .arg(nameOf(terminal), other_label, nameOf(end)));
						}
					}
				}
				device.wiring += QStringList(joined.cbegin(), joined.cend());
			}
		}
	}
	for (Device &device : devices) {
		device.wiring.removeDuplicates();
		device.wiring.sort();
	}
	return devices;
}

ProjectVersions::Changes ProjectVersions::compare(const Snapshot &before, const Snapshot &after)
{
	Changes changes;
	for (auto it = after.cbegin() ; it != after.cend() ; ++it) {
		if (!before.contains(it.key())) {
			changes.added << it.key();
			continue;
		}
		const QStringList old_wiring = before.value(it.key()).wiring;
		const QSet<QString> was(old_wiring.cbegin(), old_wiring.cend());
		const QSet<QString> now(it->wiring.cbegin(), it->wiring.cend());
		QStringList lines;
		for (const QString &line : old_wiring) {
			if (!now.contains(line)) lines << QStringLiteral("− ") + line;
		}
		for (const QString &line : it->wiring) {
			if (!was.contains(line)) lines << QStringLiteral("+ ") + line;
		}
		if (!lines.isEmpty()) {
			changes.rewired.insert(it.key(), lines);
		}
	}
	for (auto it = before.cbegin() ; it != before.cend() ; ++it) {
		if (!after.contains(it.key())) {
			changes.removed << it.key();
		}
	}
	return changes;
}

QStringList ProjectVersions::report(const Changes &changes, const Snapshot &before,
									const Snapshot &after, int from, int to,
									const QString &language)
{
	QStringList lines;
		//The date without words: the same in every language
	lines << phrase(phrase_changes, language, -1, {from, to})
		  << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
		  << QString();
	if (changes.isEmpty()) {
		lines << phrase(phrase_none, language);
		return lines;
	}
	auto device = [](const QString &label, const Snapshot &devices) {
		const QString description = devices.value(label).description;
		return description.isEmpty() ? QStringLiteral("  ") + label
									 : QStringLiteral("  %1   %2").arg(label, description);
	};
	if (!changes.added.isEmpty()) {
		lines << phrase(phrase_added, language, int(changes.added.size()));
		for (const QString &label : changes.added) lines << device(label, after);
		lines << QString();
	}
	if (!changes.removed.isEmpty()) {
		lines << phrase(phrase_removed, language, int(changes.removed.size()));
		for (const QString &label : changes.removed) lines << device(label, before);
		lines << QString();
	}
	if (!changes.rewired.isEmpty()) {
		lines << phrase(phrase_rewired, language, int(changes.rewired.size()));
		for (auto it = changes.rewired.cbegin() ; it != changes.rewired.cend() ; ++it) {
			lines << device(it.key(), after);
			for (const QString &line : it.value()) lines << QStringLiteral("      ") + line;
		}
	}
	while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
	return lines;
}

QDomElement ProjectVersions::toXml(const History &history, QDomDocument &document)
{
	QDomElement root = document.createElement(QStringLiteral("project_versions"));
	for (const Version &version : history.versions) {
		QDomElement each = document.createElement(QStringLiteral("version"));
		each.setAttribute(QStringLiteral("number"), version.number);
		each.setAttribute(QStringLiteral("date"), version.date);
		root.appendChild(each);
	}
	QDomElement last = document.createElement(QStringLiteral("devices"));
	for (auto it = history.last.cbegin() ; it != history.last.cend() ; ++it) {
		QDomElement device = document.createElement(QStringLiteral("device"));
		device.setAttribute(QStringLiteral("label"), it.key());
		if (!it->description.isEmpty()) {
			device.setAttribute(QStringLiteral("description"), it->description);
		}
		for (const QString &line : it->wiring) {
			QDomElement wire = document.createElement(QStringLiteral("wire"));
			wire.appendChild(document.createTextNode(line));
			device.appendChild(wire);
		}
		last.appendChild(device);
	}
	root.appendChild(last);
	return root;
}

ProjectVersions::History ProjectVersions::fromXml(const QDomElement &element)
{
	History history;
	if (element.isNull()) {
		return history;
	}
	for (QDomElement each = element.firstChildElement(QStringLiteral("version")) ; !each.isNull() ;
		 each = each.nextSiblingElement(QStringLiteral("version"))) {
		Version version;
		version.number = each.attribute(QStringLiteral("number")).toInt();
		version.date = each.attribute(QStringLiteral("date"));
		if (version.number > 0) {
			history.versions << version;
		}
	}
	const QDomElement last = element.firstChildElement(QStringLiteral("devices"));
	for (QDomElement device = last.firstChildElement(QStringLiteral("device")) ; !device.isNull() ;
		 device = device.nextSiblingElement(QStringLiteral("device"))) {
		Device each;
		each.description = device.attribute(QStringLiteral("description"));
		for (QDomElement wire = device.firstChildElement(QStringLiteral("wire")) ; !wire.isNull() ;
			 wire = wire.nextSiblingElement(QStringLiteral("wire"))) {
			each.wiring << wire.text();
		}
		history.last.insert(device.attribute(QStringLiteral("label")), each);
	}
	return history;
}

QList<Diagram *> ProjectVersions::setVersion(QETProject *project)
{
	QList<Diagram *> sheets;
	if (!project) {
		return sheets;
	}
	History history = project->versionHistory();
	const Snapshot now = snapshot(project);
		//The version is the revision index of the title block (Rev index,
		//%indexrev; its "version" is the program's): 1 when it has none
		//or no number, else one more (Brandon, 2026-11-27)
	TitleBlockProperties defaults = project->defaultTitleBlockProperties();
	bool number = false;
	const int written = defaults.indexrev.trimmed().toInt(&number);
	const int to = number && written >= 0 ? written + 1 : 1;
	const int from = history.current();
		//The changes since the version kept last: none the first time
	if (!history.versions.isEmpty()) {
			//With languages, written in the source one of the project, so
			//its translations are found (Brandon, 2026-12-07)
		const bool translated = project->languages().languages().size() > 1;
		const QString language = translated ? project->languages().sourceLanguage() : QString();
		const QStringList lines = report(compare(history.last, now), history.last, now, from, to, language);
		QStringList written;
		const int count = int((lines.size() + lines_per_sheet - 1) / lines_per_sheet);
		for (int index = 0 ; index < count ; ++index) {
			Diagram *sheet = project->addNewDiagram();
			if (!sheet) {
				break;
			}
			TitleBlockProperties properties = sheet->border_and_titleblock.exportTitleBlock();
			properties.title = count > 1
					? phrase(phrase_title_part, language, -1, {to, index + 1, count})
					: phrase(phrase_title, language, -1, {to});
			sheet->border_and_titleblock.importTitleBlock(properties);
			written << properties.title;
				//One text a line: each one a phrase of its own
			const QFont font = QETApp::diagramTextsFont(9);
			const qreal step = QFontMetricsF(font).lineSpacing();
			const QPointF top = sheet->border_and_titleblock.insideBorderRect().topLeft() + QPointF(20, 20);
			const QStringList here = lines.mid(index * lines_per_sheet, lines_per_sheet);
			for (int line = 0 ; line < here.size() ; ++line) {
				if (here.at(line).isEmpty()) continue;
				auto *text = new IndependentTextItem();
				text->setFont(font);
				text->setPlainText(here.at(line));
				sheet->addItem(text);
				text->setPos(top + QPointF(0, line * step));
				written << here.at(line);
			}
			sheets << sheet;
		}
		//Their translations, from FaseCAD's own in each language
		if (translated) {
			ProjectLanguages languages = project->languages();
			for (const QString &text : std::as_const(written)) languages.addPhrase(text);
			fillTranslations(languages);
			project->setLanguages(languages);
		}
	}
		//The new version in the title block of the project and of every
		//folio
	defaults.indexrev = QString::number(to);
	project->setDefaultTitleBlockProperties(defaults);
	for (Diagram *folio : project->diagrams()) {
		folio->ensureLoaded();
		TitleBlockProperties properties = folio->border_and_titleblock.exportTitleBlock();
		if (properties.indexrev != defaults.indexrev) {
			properties.indexrev = defaults.indexrev;
			folio->border_and_titleblock.importTitleBlock(properties);
		}
	}
	Version version;
	version.number = to;
	version.date = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	history.versions << version;
	history.last = now;
	project->setVersionHistory(history);
		//Title blocks show it as %{project_version} too
	DiagramContext properties = project->projectProperties();
	properties.addValue(QStringLiteral("project_version"), QString::number(to));
	project->setProjectProperties(properties);
	return sheets;
}

int ProjectVersions::fillTranslations(ProjectLanguages &languages)
{
	const QStringList added = languages.languages().mid(1);
	if (added.isEmpty()) return 0;
	const QString source = languages.sourceLanguage();
		//Each fixed phrase as the source language writes it, its numbers
		//to be found in it
	struct Pattern {const char *key; QRegularExpression match; QStringList names;};
	QList<Pattern> patterns;
	for (const char *key : phrases) {
		QSet<QString> forms;
		for (int n : {0, 1, 2, 3, 5, 11, 21, 22, 25, 101}) forms.insert(form(key, source, n));
		for (const QString &each : std::as_const(forms)) {
			Pattern pattern{key, {}, {}};
			static const QRegularExpression placeholder(QStringLiteral("%(n|[1-9])"));
				//The words escaped, each placeholder a number
			QRegularExpressionMatchIterator it = placeholder.globalMatch(each);
			QString built;
			int last = 0;
			while (it.hasNext()) {
				const QRegularExpressionMatch found = it.next();
				built += QRegularExpression::escape(each.mid(last, found.capturedStart() - last))
						+ QStringLiteral("(\\d+)");
				pattern.names << found.captured(1);
				last = found.capturedEnd();
			}
			built += QRegularExpression::escape(each.mid(last));
			pattern.match = QRegularExpression(QLatin1Char('^') + built + QLatin1Char('$'));
			patterns << pattern;
		}
	}
	std::unique_ptr<PartTexts> parts;
	int filled = 0;
	for (const QString &text : languages.phrases()) {
		QHash<QString, QString> found;
		for (const QString &language : added) {
			if (!languages.translation(text, language).isEmpty()) continue;
			if (found.isEmpty()) {
				for (const Pattern &pattern : std::as_const(patterns)) {
					const QRegularExpressionMatch match = pattern.match.match(text);
					if (!match.hasMatch()) continue;
					int n = -1;
					QMap<int, int> args;
					for (int i = 0 ; i < pattern.names.size() ; ++i) {
						const int value = match.captured(i + 1).toInt();
						if (pattern.names.at(i) == QLatin1String("n")) n = value;
						else args.insert(pattern.names.at(i).toInt(), value);
					}
					found.insert(QStringLiteral("key"), QString::fromLatin1(pattern.key));
					found.insert(QStringLiteral("n"), QString::number(n));
					QStringList values;
					for (int value : std::as_const(args)) values << QString::number(value);
					found.insert(QStringLiteral("args"), values.join(QLatin1Char(',')));
					break;
				}
				if (found.isEmpty()) found.insert(QStringLiteral("none"), QString());
			}
			QString words;
			if (found.contains(QStringLiteral("key"))) {
				const QByteArray key = found.value(QStringLiteral("key")).toLatin1();
				QList<int> args;
				for (const QString &value : found.value(QStringLiteral("args")).split(QLatin1Char(','), Qt::SkipEmptyParts))
					args << value.toInt();
					//Only a language FaseCAD has words for
				if (translatorFor(language) || language.startsWith(QLatin1String("en")))
					words = phrase(key.constData(), language, found.value(QStringLiteral("n")).toInt(), args);
			} else {
					//A device: its description in that language
				const QRegularExpressionMatch device = deviceLine().match(text);
				if (device.hasMatch()) {
					if (!parts) parts = std::make_unique<PartTexts>();
					QString description = parts->translation(device.captured(2), language);
					if (description.isEmpty())
						description = languages.translation(device.captured(2), language);
					if (!description.isEmpty())
						words = QStringLiteral("  %1   %2").arg(device.captured(1), description);
				}
			}
				//A wire line: no words to translate, the same text in
				//every language rather than an empty cell
			if (words.isEmpty() && text.startsWith(QStringLiteral("      ")))
				words = text;
			if (!words.isEmpty() && (words != text || text.startsWith(QStringLiteral("      ")))) {
				languages.setTranslation(text, language, words);
				++filled;
			}
		}
	}
	return filled;
}
