/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "dataplot.h"
#include "archivemaintainer.h"
#include "dataplotnav.h"
#include "dataeventlist.h"
#include "datakey.h"
#include "palette.h"
#include "dataset.h"
#include "graphhelpers.h"
#include "../../settingsmanager.h"
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QDateTimeAxis>
#include <QtCharts/QAreaSeries>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QDateTime>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QPen>
#include <QPainter>
#include <QVBoxLayout>
#include <cmath>

// Qt5/Qt6 compatibility for QtCharts namespace
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
QT_CHARTS_USE_NAMESPACE
#endif

namespace CustomDataGraph
{
    DataPlot::DataPlot(QWidget* parent) : QWidget(parent)
    {
        this->setMinimumHeight(150);
        this->setObjectName(QStringLiteral("DataPlot"));
        this->setAutoFillBackground(false);

        this->m_layout = new QVBoxLayout(this);
        this->m_layout->setContentsMargins(8, 4, 8, 8);
        this->m_layout->setSpacing(4);

        this->m_titleLabel = new QLabel(this);
        this->m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        this->m_layout->addWidget(this->m_titleLabel);

        this->m_chart = new QChart();
        this->m_chart->legend()->hide();
        this->m_chart->setTheme(QChart::ChartThemeLight);
        this->m_chart->setBackgroundVisible(false);
        this->m_chart->setMargins(QMargins(0, 0, 0, 0));
        this->m_chart->setPlotAreaBackgroundVisible(true);
        this->m_chart->setPlotAreaBackgroundBrush(QColor(250, 250, 250));
        this->m_chart->setPlotAreaBackgroundPen(QPen(QColor(190, 190, 190)));

        this->m_axisX = new QDateTimeAxis(this);
        this->m_axisX->setFormat(QStringLiteral("h:mm AP"));
        this->m_axisX->setLabelsColor(QColor(70, 70, 70));
        this->m_axisX->setGridLineColor(QColor(210, 210, 210));
        this->m_axisX->setLinePenColor(QColor(140, 140, 140));
        this->m_axisX->setGridLineVisible(true);

        this->m_axisY = new QValueAxis(this);
        this->m_axisY->setLabelFormat(QStringLiteral("%.2f"));
        this->m_axisY->setLabelsColor(QColor(70, 70, 70));
        this->m_axisY->setGridLineColor(QColor(210, 210, 210));
        this->m_axisY->setLinePenColor(QColor(140, 140, 140));
        this->m_axisY->setGridLineVisible(true);

        this->m_chart->addAxis(this->m_axisX, Qt::AlignBottom);
        this->m_chart->addAxis(this->m_axisY, Qt::AlignRight);

        this->m_chartView = new QChartView(this->m_chart, this);
        this->m_chartView->setRenderHint(QPainter::Antialiasing, true);
        this->m_chartView->setFrameStyle(QFrame::NoFrame);
        this->m_chartView->setRubberBand(QChartView::RectangleRubberBand);
        this->m_chartView->viewport()->installEventFilter(this);
        this->m_layout->addWidget(this->m_chartView, 1);

        this->applySelectionStyle();
    }

    void DataPlot::SetArchiveMaintainer(ArchiveMaintainer* archiveMaintainer)
    {
        this->m_archiveMaintainer = archiveMaintainer;
        this->RefreshData();
    }

    void DataPlot::SetDataPlotNav(DataPlotNav* dataPlotNav)
    {
        this->m_dataPlotNav = dataPlotNav;
        this->RefreshData();
    }

    void DataPlot::SetDataEventList(DataEventList* dataEventList)
    {
        this->m_dataEventList = dataEventList;
        Q_UNUSED(this->m_dataEventList);
    }

    void DataPlot::SetDataKey(DataKey* dataKey)
    {
        this->m_dataKey = dataKey;
        Q_UNUSED(this->m_dataKey);
    }

    void DataPlot::SetDisplayName(const QString& displayName)
    {
        this->m_displayName = displayName;
        this->updateTitle(QString());
    }

    void DataPlot::updateTitle(const QString& unit)
    {
        this->m_titleLabel->setText(unit.isEmpty() ? this->m_displayName : QStringLiteral("%1 (%2)").arg(this->m_displayName, unit));
    }

    void DataPlot::SetUnits(const QMap<QString, QString>& units)
    {
        this->m_units = units;
        this->RefreshData();
    }

    void DataPlot::SetDataSourceUUIDsToShow(const QList<QString>& dataSourceUuids)
    {
        this->m_dataSourceUUIDs = dataSourceUuids;
        this->syncSeries(this->m_dataSourceUUIDs);
        this->RefreshData();
    }

    QString DataPlot::DisplayName() const
    {
        return this->m_displayName;
    }

    void DataPlot::RefreshData()
    {
        const bool fillAreas = SettingsManager::instance().GetFillAreaUnderGraphs();
        if (fillAreas != this->m_fillAreaUnderGraphs)
        {
            const QList<QString> ids = this->m_seriesById.keys();
            for (const QString& id : ids)
                this->setSeriesCount(id, 0);
            this->m_fillAreaUnderGraphs = fillAreas;
        }

        this->syncSeries(this->m_dataSourceUUIDs);

        if (!this->m_archiveMaintainer || !this->m_dataPlotNav || this->m_dataSourceUUIDs.isEmpty())
        {
            this->syncSeries({});
            return;
        }

        const qint64 startMs = this->m_dataPlotNav->XRange.Start.toMSecsSinceEpoch();
        const qint64 endMs = this->m_dataPlotNav->XRange.End.toMSecsSinceEpoch();
        if (endMs <= startMs)
            return;

        const ArchiveInterval interval = this->m_dataPlotNav->GetCurrentArchiveInterval();
        QMap<QString, QList<QVector<QPointF>>> piecesById;

        QMap<QString, GraphUnit> unitById;
        QMap<QString, double> maxByUnit; // The axis starts at 0

        for (const QString& id : this->m_dataSourceUUIDs)
        {
            const DataSet* set = this->m_archiveMaintainer->TryGetDataSet(id, interval);
            if (!set)
                continue;

            const GraphUnit unit = GraphUnit::For(id, this->m_units.value(id));
            unitById.insert(id, unit);
            double maxY = maxByUnit.value(unit.Name, unit.Name == QStringLiteral("%") ? 100.0 : 0.0);

            const QVector<DataPoint>& points = set->Points();
            QList<QVector<QPointF>> pieces;
            bool gap = true;

            for (int i = points.size() - 1; i >= 0; --i)
            {
                const DataPoint& point = points.at(i);
                if (point.X < startMs || point.X > endMs)
                    continue;

                // C# LineRenderer: nothing is drawn where the server has no data, which is stored as -1
                if (!std::isfinite(point.Y) || point.Y < 0)
                {
                    gap = true;
                    continue;
                }
                if (gap)
                    pieces.append(QVector<QPointF>());
                gap = false;

                pieces.last().append(QPointF(static_cast<qreal>(point.X), point.Y * unit.Factor));
                maxY = qMax(maxY, point.Y * unit.Factor);
            }

            // Used memory is shown as a part of all of it
            if (const DataSet* total = this->m_archiveMaintainer->TryGetDataSet(DataSourceItemList::GetTotalMemoryId(id), interval))
            {
                for (const DataPoint& point : total->Points())
                {
                    if (point.X >= startMs && point.X <= endMs)
                        maxY = qMax(maxY, point.Y);
                }
            }
            maxByUnit.insert(unit.Name, maxY);

            piecesById.insert(id, pieces);
        }

        // One axis can't show several units: then each has its own scale, and the axis has no numbers
        const bool mixed = maxByUnit.size() > 1;
        QString unitName;
        double divisor = 1.0;
        if (maxByUnit.size() == 1)
            unitName = unitById.first().Scale(maxByUnit.first(), &divisor);
        for (auto it = piecesById.begin(); it != piecesById.end(); ++it)
        {
            const double max = maxByUnit.value(unitById.value(it.key()).Name);
            const double scale = mixed ? (max > 0 ? max : 1.0) : divisor;
            for (QVector<QPointF>& piece : it.value())
            {
                for (QPointF& point : piece)
                    point.setY(point.y() / scale);
            }
        }

        for (const QString& id : this->m_dataSourceUUIDs)
        {
            const QList<QVector<QPointF>> pieces = piecesById.value(id);
            this->setSeriesCount(id, pieces.size());

            const QList<QLineSeries*> lines = this->m_seriesById.value(id);
            for (int i = 0; i < pieces.size(); ++i)
                lines.at(i)->replace(pieces.at(i));
        }

        this->m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(startMs), QDateTime::fromMSecsSinceEpoch(endMs));
        const qint64 spanMs = endMs - startMs;
        if (spanMs <= 10LL * 60LL * 1000LL)
            this->m_axisX->setFormat(QStringLiteral("h:mm:ss AP"));
        else if (spanMs < 2LL * 24LL * 60LL * 60LL * 1000LL)
            this->m_axisX->setFormat(QStringLiteral("h:mm AP"));
        else
            this->m_axisX->setFormat(QStringLiteral("d MMM"));

        const double axisMax = mixed || maxByUnit.isEmpty() ? 1.0 : maxByUnit.first() / divisor;
        this->m_axisY->setRange(0.0, axisMax > 0 ? axisMax : 1.0);
        this->m_axisY->setTickCount(3); // More numbers don't fit in the small graphs
        this->m_axisY->applyNiceNumbers();
        const double step = this->m_axisY->max() / qMax(1, this->m_axisY->tickCount() - 1);
        const int decimals = step < 1.0 ? qMin(6, static_cast<int>(std::ceil(-std::log10(step) - 1e-9))) : 0;
        this->m_axisY->setLabelFormat(QStringLiteral("%.%1f").arg(decimals));
        this->m_axisY->setLabelsVisible(!mixed);
        this->updateTitle(unitName);
    }

    bool DataPlot::eventFilter(QObject* watched, QEvent* event)
    {
        if (this->m_chartView && watched == this->m_chartView->viewport()
            && event && event->type() == QEvent::MouseButtonPress)
        {
            emit this->Clicked();
        }

        return QObject::eventFilter(watched, event);
    }

    void DataPlot::paintEvent(QPaintEvent* event)
    {
        QWidget::paintEvent(event);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);

        const QColor borderColor = this->m_isSelected ? this->palette().highlight().color() : QColor(165, 165, 165);
        QPen borderPen(borderColor);
        borderPen.setWidth(1);
        painter.setPen(borderPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(this->rect().adjusted(0, 0, -1, -1));
    }

    void DataPlot::syncSeries(const QList<QString>& dataSourceUuids)
    {
        const QList<QString> existing = this->m_seriesById.keys();
        for (const QString& id : existing)
        {
            if (!dataSourceUuids.contains(id))
                this->setSeriesCount(id, 0);
        }
    }

    void DataPlot::setSeriesCount(const QString& id, int count)
    {
        QList<QLineSeries*>& lines = this->m_seriesById[id];
        QList<QAreaSeries*>& areas = this->m_areaSeriesById[id];

        while (lines.size() > count)
        {
            QLineSeries* line = lines.takeLast();
            if (areas.isEmpty())
            {
                this->m_chart->removeSeries(line);
            } else
            {
                QAreaSeries* area = areas.takeLast();
                this->m_chart->removeSeries(area);
                area->deleteLater();
            }
            line->deleteLater();
        }

        QPen pen(Palette::GetColour(id));
        pen.setWidthF(1.5);
        while (lines.size() < count)
        {
            auto* line = new QLineSeries(this);
            QAbstractSeries* shown = line;
            if (this->m_fillAreaUnderGraphs)
            {
                auto* area = new QAreaSeries(line, nullptr);
                area->setParent(this);
                areas.append(area);
                shown = area;
            }
            lines.append(line);
            this->m_chart->addSeries(shown);
            shown->attachAxis(this->m_axisX);
            shown->attachAxis(this->m_axisY);
        }

        // The user can change the colours
        QColor fillColor = pen.color();
        fillColor.setAlpha(70);
        for (QLineSeries* line : lines)
            line->setPen(pen);
        for (QAreaSeries* area : areas)
        {
            area->setPen(pen);
            area->setBrush(fillColor);
        }

        if (count == 0)
        {
            this->m_seriesById.remove(id);
            this->m_areaSeriesById.remove(id);
        }
    }

    void DataPlot::applySelectionStyle()
    {
        this->update();
    }
}
