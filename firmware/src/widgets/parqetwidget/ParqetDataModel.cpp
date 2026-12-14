#include "ParqetDataModel.h"
#include "Utils.h"
#include "config_helper.h"
#include <ArduinoLog.h>

ParqetDataModel::ParqetDataModel() {
}

ParqetDataModel::~ParqetDataModel() {
    delete[] m_holdings;
    delete[] m_chartdata;
}

void sortHoldings(ParqetHoldingDataModel *holdings, int size) {
    if (!holdings || size <= 1) {
        return;
    }
    for (int i = 0; i < size - 1; i++) {
        for (int j = 0; j < size - i - 1; j++) {
            if (holdings[j].getCurrentValue() < holdings[j + 1].getCurrentValue()) {
                ParqetHoldingDataModel temp = holdings[j];
                holdings[j] = holdings[j + 1];
                holdings[j + 1] = temp;
            }
        }
    }
}

void ParqetDataModel::setHoldings(ParqetHoldingDataModel *holdings, int count) {
    Log.traceln("ParqetDataModel::setHoldings() count=%d", count);
    if (holdings == m_holdings) {
        return;
    }
    // Delete old array
    delete[] m_holdings;
    // Assign new array
    sortHoldings(holdings, count);
    m_holdings = holdings;
    m_holdingsCount = (holdings && count > 0) ? count : 0;
}

ParqetHoldingDataModel &ParqetDataModel::getHolding(int index) {
    return m_holdings[index];
}

void ParqetDataModel::setChartData(float *chartData, int count) {
    Log.traceln("ParqetDataModel::setChartData() count=%d", count);
    if (chartData == m_chartdata) {
        return;
    }
    // Delete old array
    delete[] m_chartdata;
    // Assign new array
    m_chartdata = chartData;
    m_chartdataCount = (chartData && count > 0) ? count : 0;
}

void ParqetDataModel::clearChartData() {
    Log.traceln("ParqetDataModel::clearChartData()");
    setChartData(nullptr, 0);
}

float *ParqetDataModel::getChartData() {
    return m_chartdata;
}

int ParqetDataModel::getHoldingsCount() {
    return m_holdingsCount;
}

int ParqetDataModel::getChartDataCount() {
    return m_chartdataCount;
}

void ParqetDataModel::getChartDataScale(uint8_t maxY, float &scale, float &minVal, float &maxVal, float &chartMinVal) {
    float _minVal = infinityf();
    float _maxVal = -infinityf();
    for (int i = 0; i < m_chartdataCount; i++) {
        if (m_chartdata[i] < _minVal)
            _minVal = m_chartdata[i];
        if (m_chartdata[i] > _maxVal)
            _maxVal = m_chartdata[i];
    }
    float zero = 0;
    // the chart will always show zero, we need to take that into account for our scale
    float delta = max(_maxVal, zero) - min(_minVal, zero);
    if (delta == 0) {
        // avoid Div by zero
        scale = 1;
    } else {
        scale = maxY / delta;
    }
    minVal = _minVal;
    maxVal = _maxVal;
    chartMinVal = min(_minVal, zero);
}