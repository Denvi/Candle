// This file is a part of "Candle" application.
// Copyright 2015-2021 Hayrullin Denis Ravilevich

#include "gcodetablemodel.h"

GCodeTableModel::GCodeTableModel(QObject *parent) :
    QAbstractTableModel(parent)
{
    m_headers << tr("#") << tr("Command") << tr("State") << tr("Response") << tr("Line") << tr("Args");
}

QVariant GCodeTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) return QVariant();

    if (index.row() >= m_data.size()) return QVariant();

    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        switch (index.column())
        {
        case 0: return index.row() == this->rowCount() - 1 ? QString() : QString::number(index.row() + 1);
        case 1: return commandAt(index.row());
        case 2:
            if (index.row() == this->rowCount() - 1) return QString();
            switch (m_data.at(index.row()).state) {
            case GCodeItem::InQueue: return tr("In queue");
            case GCodeItem::Sent: return tr("Sent");
            case GCodeItem::Processed: return tr("Processed");
            case GCodeItem::Skipped: return tr("Skipped");
            }
            return tr("Unknown");
        case 3: return m_data.at(index.row()).response;
        case 4: return m_data.at(index.row()).line;
        case 5: return QVariant::fromValue(m_data.at(index.row()).args);
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case 0: return Qt::AlignCenter;
        default: return Qt::AlignVCenter;
        }
    }

    return QVariant();
}

bool GCodeTableModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (index.isValid() && role == Qt::EditRole)
    {
        switch (index.column())
        {
            case 0:
                return false;
            case 1:
                {
                    auto oldCommand = commandAt(index.row());
                    auto newCommand = value.toString().toUtf8();

                    if (newCommand != oldCommand)
                    {
                        m_data[index.row()].command = newCommand;
                        m_data[index.row()].command.squeeze();
                        m_data[index.row()].srcOffset = -1;
                        m_data[index.row()].srcLength = -1;
                        emit commandChanged(index.row(), oldCommand, newCommand);
                    }
                }
                break;
            case 2:
                m_data[index.row()].state = value.toInt();
                break;
            case 3:
                m_data[index.row()].response = value.toString().toUtf8();
                m_data[index.row()].response.squeeze();
                break;
            case 4:
                m_data[index.row()].line = value.toInt();
                break;
            case 5:
                m_data[index.row()].args = value.value<QList<QByteArray>>();
                break;
        }

        emit dataChanged(index, index);

        return true;
    }

    return false;
}

void GCodeTableModel::setCommand(int row, const QByteArray &command)
{
    m_data[row].command = command;
    m_data[row].command.squeeze();
    m_data[row].args = QList<QByteArray>();
    m_data[row].srcOffset = -1;
    m_data[row].srcLength = -1;

    auto index = this->index(row, 1);
    emit dataChanged(this->index(row, 1), this->index(row, 5));
}

void GCodeTableModel::insertCommands(int row, const QList<QByteArray> &commands)
{
    insertRows(row, commands.count());

    for (auto i = 0; i < commands.count(); i++)
        setCommand(row + i, commands.at(i));

    emit commandsInserted(row, commands);
}

void GCodeTableModel::addRow(int row)
{
    insertRow(row);

    emit rowAdded(row);
}

bool GCodeTableModel::insertRows(int row, int count, const QModelIndex &parent)
{
    if (row > rowCount())
        return false;

    beginInsertRows(parent, row, row + count - 1);

    QList<GCodeItem> newData;
    newData.reserve(m_data.size() + count);

    for (int i = 0; i < row; i++)
        newData.append(std::move(m_data[i]));

    for (int i = 0; i < count; i++)
        newData.append(GCodeItem());

    for (int i = row; i < m_data.size(); i++)
        newData.append(std::move(m_data[i]));

    m_data = std::move(newData);

    endInsertRows();

    return true;    
}

bool GCodeTableModel::insertRow(int row, const QModelIndex &parent)
{
    if (row > rowCount())
        return false;

    beginInsertRows(parent, row, row);

    m_data.insert(row, GCodeItem());

    endInsertRows();

    return true;
}

bool GCodeTableModel::removeRow(int row, const QModelIndex &parent)
{
    beginRemoveRows(parent, row, row);
    m_data.removeAt(row);
    endRemoveRows();
    return true;
}

bool GCodeTableModel::removeRows(int row, int count, const QModelIndex &parent)
{
    beginRemoveRows(parent, row, row + count - 1);
    m_data.erase(m_data.begin() + row, m_data.begin() + row + count);
    endRemoveRows();
    return true;
}

void GCodeTableModel::clear()
{
    beginResetModel();
    m_data.clear();
    m_source.reset();
    endResetModel();
}

int GCodeTableModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)

    return m_data.size();
}

int GCodeTableModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)

    return 6;
}

QVariant GCodeTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) return QVariant();
    if (orientation == Qt::Horizontal) return m_headers.at(section);
    else return QString::number(section + 1);
}

Qt::ItemFlags GCodeTableModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    if (index.column() == 1) return QAbstractTableModel::flags(index) | Qt::ItemIsEditable;
    else return QAbstractTableModel::flags(index);
}

QList<GCodeItem> &GCodeTableModel::data()
{
    return m_data;
}

void GCodeTableModel::setSource(const QSharedPointer<ProgramSource> &source)
{
    m_source = source;
}

QByteArray GCodeTableModel::commandAt(int row) const
{
    const GCodeItem &item = m_data.at(row);

    if (!item.command.isNull())
        return item.command;

    if (item.srcLength >= 0 && m_source && m_source->isOpen())
        return m_source->lineText(item.srcOffset, item.srcLength).trimmed().toUtf8();

    return QByteArray();
}

bool GCodeTableModel::isLazy(int row) const
{
    const GCodeItem &item = m_data.at(row);
    return item.command.isNull() && item.srcLength >= 0;
}

void GCodeTableModel::materializeRow(int row)
{
    if (!isLazy(row))
        return;

    m_data[row].command = commandAt(row);
    m_data[row].srcOffset = -1;
    m_data[row].srcLength = -1;
}

void GCodeTableModel::materializeAll()
{
    for (int i = 0; i < m_data.size(); i++)
        materializeRow(i);

    m_source.reset();
}
