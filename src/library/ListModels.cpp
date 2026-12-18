#include "ListModels.h"

// ---------- PlaylistListModel ----------

int PlaylistListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());   // у списка нет «вложенных» строк
}

QVariant PlaylistListModel::data(const QModelIndex &index, int role) const
{
    const spotify::Playlist *p = at(index.row());
    if (!p)
        return {};
    switch (role) {
    case IdRole: return p->id;
    case UriRole: return p->uri;
    case NameRole: return p->name;
    case ImageUrlRole: return p->imageUrl;
    case TrackCountRole: return p->trackCount;
    case OwnerRole: return p->ownerName;
    }
    return {};
}

QHash<int, QByteArray> PlaylistListModel::roleNames() const
{
    return { { IdRole, "playlistId" }, { UriRole, "uri" },         { NameRole, "name" },
             { ImageUrlRole, "imageUrl" }, { TrackCountRole, "trackCount" }, { OwnerRole, "ownerName" } };
}

void PlaylistListModel::clear()
{
    beginResetModel();   // «всё поменялось» — ListView пересоздаст строки
    m_items.clear();
    endResetModel();
    emit countChanged();
}

void PlaylistListModel::append(const QList<spotify::Playlist> &items)
{
    if (items.isEmpty())
        return;
    // begin/endInsertRows сообщают ListView, какие строки добавились, — остальные он не трогает.
    beginInsertRows({}, int(m_items.size()), int(m_items.size() + items.size() - 1));
    m_items.append(items);
    endInsertRows();
    emit countChanged();
}

const spotify::Playlist *PlaylistListModel::at(int row) const
{
    return (row >= 0 && row < m_items.size()) ? &m_items[row] : nullptr;
}

// ---------- TrackListModel ----------

int TrackListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant TrackListModel::data(const QModelIndex &index, int role) const
{
    const spotify::Track *t = at(index.row());
    if (!t)
        return {};
    switch (role) {
    case IdRole: return t->id;
    case UriRole: return t->uri;
    case NameRole: return t->name;
    case ArtistsRole: return t->artistNames();
    case AlbumRole: return t->album.name;
    case DurationRole: return t->durationMs;
    case ImageUrlRole: return t->album.imageUrl;
    }
    return {};
}

QHash<int, QByteArray> TrackListModel::roleNames() const
{
    return { { IdRole, "trackId" },   { UriRole, "uri" },          { NameRole, "name" },
             { ArtistsRole, "artists" }, { AlbumRole, "album" },   { DurationRole, "durationMs" },
             { ImageUrlRole, "imageUrl" } };
}

void TrackListModel::clear()
{
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

void TrackListModel::append(const QList<spotify::Track> &items)
{
    if (items.isEmpty())
        return;
    beginInsertRows({}, int(m_items.size()), int(m_items.size() + items.size() - 1));
    m_items.append(items);
    endInsertRows();
    emit countChanged();
}

const spotify::Track *TrackListModel::at(int row) const
{
    return (row >= 0 && row < m_items.size()) ? &m_items[row] : nullptr;
}

QStringList TrackListModel::uris() const
{
    QStringList result;
    result.reserve(m_items.size());
    for (const spotify::Track &t : m_items)
        result.append(t.uri);
    return result;
}

// ---------- CardListModel ----------

int CardListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant CardListModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_items.size())
        return {};
    const Card &c = m_items[index.row()];
    switch (role) {
    case IdRole: return c.id;
    case UriRole: return c.uri;
    case NameRole: return c.name;
    case SubtitleRole: return c.subtitle;
    case ImageUrlRole: return c.imageUrl;
    }
    return {};
}

QHash<int, QByteArray> CardListModel::roleNames() const
{
    return { { IdRole, "itemId" }, { UriRole, "uri" }, { NameRole, "name" },
             { SubtitleRole, "subtitle" }, { ImageUrlRole, "imageUrl" } };
}

void CardListModel::setItems(const QList<Card> &items)
{
    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}
