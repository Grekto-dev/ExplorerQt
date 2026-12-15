// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfiledetails.h"

#include "explorerdatetime.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <private/qzipreader_p.h>

#include <cerrno>
#include <functional>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char** environ;

namespace PCManFM {
namespace ExplorerFileDetails {

namespace {
const char* const kCtx = "PCManFM::ExplorerProperties";

// Canonical name (Windows System.* without the prefix) -> pt-BR label measured on the VM (Windows 11 pt-BR, 2026-12-14).
struct FieldDef { const char* key; const char* label; };
const FieldDef kFields[] = {
    {"PropGroup.Description", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Descrição")},
    {"PropGroup.Origin", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Origem")},
    {"PropGroup.Image", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Imagem")},
    {"PropGroup.Camera", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Câmera")},
    {"PropGroup.PhotoAdvanced", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Foto avançada")},
    {"PropGroup.GPS", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "GPS")},
    {"PropGroup.FileSystem", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Arquivo")},
    {"PropGroup.Media", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Mídia")},
    {"PropGroup.Audio", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Áudio")},
    {"PropGroup.Video", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Vídeo")},
    {"PropGroup.Content", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Conteúdo")},
    {"Title", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Título")},
    {"Subject", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Assunto")},
    {"Rating", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Classificação")},
    {"Keywords", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Marcas")},
    {"Photo.PeopleNames", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Pessoas")},
    {"Comment", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Comentários")},
    {"Category", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Categorias")},
    {"Media.SubTitle", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Legenda")},
    {"Author", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Autores")},
    {"Photo.DateTaken", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tirada Em")},
    {"ApplicationName", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Nome do programa")},
    {"DateAcquired", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Data da aquisição")},
    {"Copyright", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Direitos autorais")},
    {"Image.ImageID", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Identificação de Imagem")},
    {"Image.Dimensions", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Dimensões")},
    {"Image.HorizontalSize", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Largura")},
    {"Image.VerticalSize", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Altura")},
    {"Image.HorizontalResolution", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Resolução horizontal")},
    {"Image.VerticalResolution", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Resolução vertical")},
    {"Image.BitDepth", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Intensidade de bits")},
    {"Image.Compression", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Compactação")},
    {"Image.ResolutionUnit", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Unidade de resolução")},
    {"Image.ColorSpace", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Representação de cores")},
    {"Image.CompressedBitsPerPixel", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Bits/pixel compactados")},
    {"Photo.CameraManufacturer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Fabricante da câmera")},
    {"Photo.CameraModel", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modelo da câmera")},
    {"Photo.FNumber", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Escala de número f")},
    {"Photo.ExposureTime", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tempo de exposição")},
    {"Photo.ISOSpeed", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Velocidade ISO")},
    {"Photo.ExposureBias", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Ajuste de exposição")},
    {"Photo.FocalLength", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Distância focal")},
    {"Photo.MaxAperture", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Abertura máxima")},
    {"Photo.MeteringMode", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modo de medição")},
    {"Photo.SubjectDistance", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Distância do objeto")},
    {"Photo.Flash", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modo do flash")},
    {"Photo.FlashEnergy", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Energia do flash")},
    {"Photo.FocalLengthInFilm", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Distância focal de 35 mm")},
    {"Photo.LensManufacturer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Fabricante da lente")},
    {"Photo.LensModel", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modelo da lente")},
    {"Photo.FlashManufacturer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Fabricante do flash")},
    {"Photo.FlashModel", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modelo do flash")},
    {"Photo.CameraSerialNumber", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Número de série da câmera")},
    {"Photo.Contrast", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contraste")},
    {"Photo.Brightness", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Brilho")},
    {"Photo.LightSource", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Fonte de luz")},
    {"Photo.ExposureProgram", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modo de exposição")},
    {"Photo.Saturation", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Saturação")},
    {"Photo.Sharpness", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Nitidez")},
    {"Photo.WhiteBalance", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Balanço de branco")},
    {"Photo.PhotometricInterpretation", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Interpretação fotométrica")},
    {"Photo.DigitalZoom", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Zoom Digital")},
    {"Photo.EXIFVersion", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Versão de EXIF")},
    {"GPS.Latitude", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Latitude")},
    {"GPS.Longitude", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Longitude")},
    {"GPS.Altitude", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Altitude")},
    {"ItemNameDisplay", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Nome")},
    {"ItemType", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tipo de item")},
    {"ItemTypeText", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tipo")},
    {"ItemFolderPathDisplay", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Local do arquivo")},
    {"DateCreated", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Data da criação")},
    {"DateModified", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Data de modificação")},
    {"Size", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tamanho")},
    {"FileAttributes", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Atributos")},
    {"StorageProviderState", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Status de disponibilidade")},
    {"OfflineAvailability", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Disponibilidade")},
    {"OfflineStatus", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Status Offline")},
    {"SharedWith", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Compartilhado com")},
    {"FileOwner", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Proprietário")},
    {"ComputerName", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Computador")},
    {"Music.Artist", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Artistas participantes")},
    {"Music.AlbumArtist", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Artista do Álbum")},
    {"Music.AlbumTitle", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Álbum")},
    {"Media.Year", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Ano")},
    {"Media.DateReleased", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Data de lançamento")},
    {"Music.TrackNumber", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Número")},
    {"Music.Genre", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Gênero")},
    {"Media.Duration", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Comprimento")},
    {"Audio.EncodingBitrate", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Taxa de bits")},
    {"Audio.ChannelCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Canais")},
    {"Audio.SampleRate", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Taxa de amostragem de áudio")},
    {"Audio.SampleSize", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tamanho da amostra de áudio")},
    {"Video.FrameWidth", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Largura do quadro")},
    {"Video.FrameHeight", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Altura do quadro")},
    {"Video.EncodingBitrate", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Taxa de dados")},
    {"Video.TotalBitrate", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Taxa de bits total")},
    {"Video.FrameRate", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Taxa de quadros")},
    {"Video.Director", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Diretores")},
    {"Media.Producer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Produtores")},
    {"Media.Writer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Escritores")},
    {"Media.Publisher", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Fornecedor")},
    {"Media.ContentDistributor", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Provedor de Conteúdo")},
    {"Media.DateEncoded", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Mídia criada")},
    {"Media.EncodedBy", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Codificado por")},
    {"Media.AuthorUrl", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "URL do autor")},
    {"Media.PromotionUrl", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "URL da promoção")},
    {"ParentalRating", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Classificação de Controle dos Pais")},
    {"ParentalRatingReason", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Motivo da classificação de controle dos pais")},
    {"Music.Composer", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Compositores")},
    {"Music.Conductor", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Maestro")},
    {"Music.ContentGroupDescription", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Descrição do grupo")},
    {"Music.Period", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Ponto")},
    {"Music.Mood", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tom")},
    {"Music.PartOfSet", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Parte do Conjunto")},
    {"Music.InitialKey", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tecla inicial")},
    {"Music.BeatsPerMinute", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Batidas por minuto")},
    {"DRM.IsProtected", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Protegido")},
    {"Music.IsCompilation", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Parte de uma compilação")},
    {"Company", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Empresa")},
    {"FileVersion", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Versão do arquivo")},
    {"Fonts.FontEmbeddability", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Inserção de fonte")},
    {"Trademarks", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Marcas registradas")},
    {"FileDescription", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Descrição do arquivo")},
    {"DRM.Description", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Descrição da licença")},
    {"Software.ProductName", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Nome do produto")},
    {"Software.ProductVersion", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Versão do produto")},
    {"Language", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Idioma")},
    {"OriginalFileName", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Nome do arquivo original")},
    {"Document.LastAuthor", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Salvo por")},
    {"Document.RevisionNumber", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Número da revisão")},
    {"Document.Manager", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Gerente")},
    {"Document.DateCreated", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Conteúdo Criado")},
    {"Document.DateSaved", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Salvo em")},
    {"Document.TotalEditingTime", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Tempo total de edição")},
    {"ContentStatus", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Status do conteúdo")},
    {"Document.PageCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Páginas")},
    {"Document.WordCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contagem de palavras")},
    {"Document.CharacterCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contagem de caracteres")},
    {"Document.LineCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contagem de linhas")},
    {"Document.ParagraphCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contagem de parágrafos")},
    {"Document.Template", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Modelo")},
    {"Document.SlideCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Slides")},
    {"Document.NoteCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Anotações")},
    {"Document.HiddenSlideCount", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Contagem de itens ocultos")},
    {"Document.PresentationFormat", QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Formato da apresentação")},
};

// The measured System.PropList.FullDetails of each type ("System." dropped). Office/ODF/PDF: the VM has no handler for them (only the
// File group shows); the Description/Origin/Content rows are those of the Office handler (INFERRED) and all hidden while empty.
const char* const kFileMedia = "PropGroup.FileSystem;ItemNameDisplay;ItemType;ItemFolderPathDisplay;DateCreated;DateModified;Size;FileAttributes;"
                               "OfflineAvailability;OfflineStatus;SharedWith;FileOwner;ComputerName";
const char* const kFileVideo = "PropGroup.FileSystem;ItemNameDisplay;ItemType;ItemFolderPathDisplay;Size;DateCreated;DateModified;FileAttributes;"
                               "OfflineAvailability;OfflineStatus;SharedWith;FileOwner;ComputerName";
const char* const kFileGeneric = "PropGroup.FileSystem;ItemNameDisplay;ItemTypeText;ItemFolderPathDisplay;Size;DateCreated;DateModified;FileAttributes;"
                                 "*StorageProviderState;*OfflineAvailability;*OfflineStatus;*SharedWith;*FileOwner;*ComputerName";
const char* const kPhotoHead = "PropGroup.Description;Title;Subject;Rating;Keywords;*Photo.PeopleNames;Comment;";
const char* const kPngHead = "PropGroup.Description;Title;Rating;Keywords;*Photo.PeopleNames;Comment;";
const char* const kPhotoBody =
    "PropGroup.Origin;Author;Photo.DateTaken;ApplicationName;DateAcquired;Copyright;"
    "PropGroup.Image;Image.ImageID;Image.Dimensions;Image.HorizontalSize;Image.VerticalSize;Image.HorizontalResolution;Image.VerticalResolution;"
    "Image.BitDepth;Image.Compression;Image.ResolutionUnit;Image.ColorSpace;Image.CompressedBitsPerPixel;"
    "PropGroup.Camera;Photo.CameraManufacturer;Photo.CameraModel;Photo.FNumber;Photo.ExposureTime;Photo.ISOSpeed;Photo.ExposureBias;Photo.FocalLength;"
    "Photo.MaxAperture;Photo.MeteringMode;Photo.SubjectDistance;Photo.Flash;Photo.FlashEnergy;Photo.FocalLengthInFilm;"
    "PropGroup.PhotoAdvanced;Photo.LensManufacturer;Photo.LensModel;Photo.FlashManufacturer;Photo.FlashModel;Photo.CameraSerialNumber;Photo.Contrast;"
    "Photo.Brightness;Photo.LightSource;Photo.ExposureProgram;Photo.Saturation;Photo.Sharpness;Photo.WhiteBalance;Photo.PhotometricInterpretation;"
    "Photo.DigitalZoom;Photo.EXIFVersion;PropGroup.GPS;*GPS.Latitude;*GPS.Longitude;*GPS.Altitude;";
const char* const kBasicImage = "PropGroup.Image;Image.Dimensions;Image.HorizontalSize;Image.VerticalSize;Image.BitDepth;";
const char* const kVideo =
    "PropGroup.Description;Title;Media.SubTitle;Rating;Keywords;Comment;PropGroup.Video;Media.Duration;Video.FrameWidth;Video.FrameHeight;"
    "Video.EncodingBitrate;Video.TotalBitrate;Video.FrameRate;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;"
    "PropGroup.Media;Music.Artist;Media.Year;Music.Genre;PropGroup.Origin;Video.Director;Media.Producer;Media.Writer;Media.Publisher;"
    "Media.ContentDistributor;Media.DateEncoded;Media.EncodedBy;Media.AuthorUrl;Media.PromotionUrl;Copyright;PropGroup.Content;ParentalRating;"
    "ParentalRatingReason;Music.Composer;Music.Conductor;Music.Period;Music.Mood;Music.PartOfSet;Music.InitialKey;Music.BeatsPerMinute;DRM.IsProtected;";
const char* const kAvi =
    "PropGroup.Description;Title;Media.SubTitle;Rating;PropGroup.Video;Media.Duration;Video.FrameWidth;Video.FrameHeight;Video.EncodingBitrate;"
    "Video.TotalBitrate;Video.FrameRate;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;PropGroup.Media;Music.Artist;"
    "Media.Year;Music.Genre;PropGroup.Origin;Media.DateEncoded;Copyright;PropGroup.Content;ParentalRating;ParentalRatingReason;";
const char* const kMp3 =
    "PropGroup.Description;Title;Media.SubTitle;Rating;Comment;PropGroup.Media;Music.Artist;Music.AlbumArtist;Music.AlbumTitle;Media.Year;"
    "Music.TrackNumber;Music.Genre;Media.Duration;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;PropGroup.Origin;"
    "Media.Publisher;Media.EncodedBy;Media.AuthorUrl;Copyright;PropGroup.Content;ParentalRatingReason;Music.Composer;Music.Conductor;"
    "Music.ContentGroupDescription;Music.Mood;Music.PartOfSet;Music.InitialKey;Music.BeatsPerMinute;DRM.IsProtected;Music.IsCompilation;";
const char* const kFlac =
    "PropGroup.Description;Title;Media.SubTitle;Rating;Keywords;Comment;PropGroup.Media;Music.Artist;Music.AlbumArtist;Music.AlbumTitle;Media.Year;"
    "Media.DateReleased;Music.TrackNumber;Music.Genre;Media.Duration;PropGroup.Audio;Audio.EncodingBitrate;PropGroup.Origin;Media.Producer;"
    "Media.Publisher;Media.ContentDistributor;Media.DateEncoded;Media.EncodedBy;Media.AuthorUrl;Media.PromotionUrl;Copyright;PropGroup.Content;"
    "ParentalRating;ParentalRatingReason;Music.Composer;Music.Conductor;Music.ContentGroupDescription;Music.Period;Music.Mood;Music.PartOfSet;"
    "Music.InitialKey;Music.BeatsPerMinute;DRM.IsProtected;Music.IsCompilation;";
const char* const kMusic =
    "PropGroup.Description;Title;Media.SubTitle;Rating;Keywords;Comment;PropGroup.Media;Music.Artist;Music.AlbumArtist;Music.AlbumTitle;Media.Year;"
    "Music.TrackNumber;Music.Genre;Media.Duration;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;PropGroup.Origin;"
    "Media.Producer;Media.Publisher;Media.ContentDistributor;Media.DateEncoded;Media.EncodedBy;Media.AuthorUrl;Media.PromotionUrl;Copyright;"
    "PropGroup.Content;ParentalRating;ParentalRatingReason;Music.Composer;Music.Conductor;Music.ContentGroupDescription;Music.Period;Music.Mood;"
    "Music.PartOfSet;Music.InitialKey;Music.BeatsPerMinute;DRM.IsProtected;Music.IsCompilation;";
const char* const kWav =
    "PropGroup.Description;Title;Media.SubTitle;Rating;PropGroup.Media;Music.Artist;Music.AlbumTitle;Media.Year;Music.TrackNumber;Music.Genre;"
    "Media.Duration;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;Audio.SampleSize;PropGroup.Origin;Media.DateEncoded;"
    "Copyright;PropGroup.Content;ParentalRating;ParentalRatingReason;";
const char* const kOgg = "PropGroup.Media;Media.Duration;PropGroup.Video;Video.FrameWidth;Video.FrameHeight;Video.EncodingBitrate;Video.TotalBitrate;"
                         "Video.FrameRate;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;";
const char* const kOpus = "PropGroup.Media;Media.Duration;PropGroup.Audio;Audio.EncodingBitrate;Audio.ChannelCount;Audio.SampleRate;";
const char* const kFont = "PropGroup.Description;Title;ItemTypeText;Company;FileVersion;Fonts.FontEmbeddability;Author;Copyright;Trademarks;"
                          "FileDescription;DRM.Description";
const char* const kProgram = "PropGroup.Description;FileDescription;ItemTypeText;FileVersion;Software.ProductName;Software.ProductVersion;Copyright;"
                             "*Category;*Comment;Size;DateModified;Language;*Trademarks;*OriginalFileName";
const char* const kZip = "PropGroup.Description;ItemNameDisplay;ItemTypeText;Size";
const char* const kDocument =
    "PropGroup.Description;*Title;*Subject;*Keywords;*Category;*Comment;PropGroup.Origin;*Author;*Document.LastAuthor;*Document.RevisionNumber;"
    "*ApplicationName;*Company;*Document.Manager;*Document.DateCreated;*Document.DateSaved;*Document.TotalEditingTime;PropGroup.Content;*ContentStatus;"
    "*Document.PageCount;*Document.WordCount;*Document.CharacterCount;*Document.LineCount;*Document.ParagraphCount;*Document.Template;"
    "*Document.SlideCount;*Document.NoteCount;*Document.HiddenSlideCount;*Document.PresentationFormat;";

QList<Line> parseList(const QString& list) {
    QList<Line> out;
    for(const QString& part : list.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        Line l;
        l.hideIfEmpty = part.startsWith(QLatin1Char('*'));
        l.key = l.hideIfEmpty ? part.mid(1) : part;
        l.group = l.key.startsWith(QLatin1String("PropGroup."));
        out << l;
    }
    return out;
}

QString ext(const QString& fileName) {
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? QString() : fileName.mid(dot + 1).toLower();
}

QString trc(const char* s) { return QCoreApplication::translate(kCtx, s); }

qint64 monotonicMs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}
}  // namespace

QString Line::label() const {
    for(const auto& f : kFields)
        if(key == QLatin1String(f.key)) return QCoreApplication::translate(kCtx, f.label);
    return key;
}

Kind kindFor(const QString& fileName) {
    static const QHash<QString, Kind> map = [] {
        QHash<QString, Kind> m;
        for(const char* e : {"jpg", "jpeg", "jpe", "jfif", "tif", "tiff", "webp", "heic", "heif", "jxr", "wdp", "dng", "avif", "jxl"}) m.insert(QLatin1String(e), Kind::Photo);
        m.insert(QStringLiteral("png"), Kind::Png);
        for(const char* e : {"gif", "bmp", "dib", "ico"}) m.insert(QLatin1String(e), Kind::BasicImage);
        for(const char* e : {"mp4", "m4v", "mov", "mkv", "webm", "wmv", "3gp", "3g2", "asf", "mts", "m2ts", "ts", "mpg", "mpeg", "ogv"}) m.insert(QLatin1String(e), Kind::Video);
        m.insert(QStringLiteral("avi"), Kind::Avi);
        m.insert(QStringLiteral("mp3"), Kind::Mp3);
        m.insert(QStringLiteral("flac"), Kind::Flac);
        for(const char* e : {"m4a", "wma", "aac", "adts", "alac"}) m.insert(QLatin1String(e), Kind::Music);
        m.insert(QStringLiteral("wav"), Kind::Wav);
        for(const char* e : {"ogg", "oga"}) m.insert(QLatin1String(e), Kind::Ogg);
        m.insert(QStringLiteral("opus"), Kind::Opus);
        for(const char* e : {"ttf", "otf", "ttc"}) m.insert(QLatin1String(e), Kind::Font);
        for(const char* e : {"exe", "dll", "msi", "sys", "ocx", "cpl"}) m.insert(QLatin1String(e), Kind::Program);
        m.insert(QStringLiteral("zip"), Kind::Zip);
        for(const char* e : {"docx", "docm", "dotx", "xlsx", "xlsm", "xltx", "pptx", "pptm", "potx", "ppsx"}) m.insert(QLatin1String(e), Kind::Office);
        for(const char* e : {"odt", "ods", "odp", "odg"}) m.insert(QLatin1String(e), Kind::OpenDocument);
        m.insert(QStringLiteral("pdf"), Kind::Pdf);
        return m;
    }();
    return map.value(ext(fileName), Kind::Generic);
}

QList<Line> profile(Kind kind) {
    QString list;
    switch(kind) {
    case Kind::Photo: list = QLatin1String(kPhotoHead) + QLatin1String(kPhotoBody) + QLatin1String(kFileMedia); break;
    case Kind::Png: list = QLatin1String(kPngHead) + QLatin1String(kPhotoBody) + QLatin1String(kFileMedia); break;
    case Kind::BasicImage: list = QLatin1String(kBasicImage) + QLatin1String(kFileMedia); break;
    case Kind::Video: list = QLatin1String(kVideo) + QLatin1String(kFileVideo); break;
    case Kind::Avi: list = QLatin1String(kAvi) + QLatin1String(kFileVideo); break;
    case Kind::Mp3: list = QLatin1String(kMp3) + QLatin1String(kFileMedia); break;
    case Kind::Flac: list = QLatin1String(kFlac) + QLatin1String(kFileMedia); break;
    case Kind::Music: list = QLatin1String(kMusic) + QLatin1String(kFileMedia); break;
    case Kind::Wav: list = QLatin1String(kWav) + QLatin1String(kFileMedia); break;
    case Kind::Ogg: list = QLatin1String(kOgg) + QLatin1String(kFileVideo); break;
    case Kind::Opus: list = QLatin1String(kOpus) + QLatin1String(kFileVideo); break;
    case Kind::Font: list = QLatin1String(kFont); break;
    case Kind::Program: list = QLatin1String(kProgram); break;
    case Kind::Zip: list = QLatin1String(kZip); break;
    case Kind::Office:
    case Kind::OpenDocument:
    case Kind::Pdf: list = QLatin1String(kDocument) + QLatin1String(kFileGeneric); break;
    case Kind::Generic: list = QLatin1String(kFileGeneric); break;
    }
    return parseList(list);
}

QList<Line> commonProfile(const QList<Kind>& kinds) {
    if(kinds.isEmpty()) return {};
    QList<Line> out = profile(kinds.front());
    for(qsizetype i = 1; i < kinds.size(); ++i) {
        if(kinds[i] == kinds.front()) continue;
        const QList<Line> other = profile(kinds[i]);
        QList<Line> kept;
        for(const Line& l : out) {
            for(const Line& o : other)
                if(o.key == l.key) { Line k = l; k.hideIfEmpty = l.hideIfEmpty || o.hideIfEmpty; kept << k; break; }
        }
        out = kept;
    }
    // a group header with nothing under it goes too
    QList<Line> cleaned;
    for(qsizetype i = 0; i < out.size(); ++i) {
        if(out[i].group && (i + 1 == out.size() || out[i + 1].group)) continue;
        cleaned << out[i];
    }
    return cleaned;
}

QString multipleValuesText() { return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "(diversos valores)")); }

bool isDateKey(const QString& key) {
    return key == QLatin1String("DateCreated") || key == QLatin1String("DateModified") || key == QLatin1String("Photo.DateTaken") ||
           key == QLatin1String("DateAcquired") || key == QLatin1String("Media.DateEncoded") || key == QLatin1String("Document.DateCreated") ||
           key == QLatin1String("Document.DateSaved");
}

Values merge(const QList<Values>& perFile) {
    if(perFile.isEmpty()) return {};
    if(perFile.size() == 1) return perFile.front();
    QSet<QString> keys;
    for(const auto& v : perFile)
        for(auto it = v.cbegin(); it != v.cend(); ++it) keys.insert(it.key());
    Values out;
    for(const QString& key : keys) {
        if(key == QLatin1String("Size@bytes")) continue;
        if(key == QLatin1String("Size")) {
            qulonglong sum = 0;
            for(const auto& v : perFile) sum += v.value(QStringLiteral("Size@bytes")).toULongLong();
            out.insert(QStringLiteral("Size@sum"), QString::number(sum));   // the dialog formats it
            continue;
        }
        if(isDateKey(key)) {
            QString best;
            qint64 bestT = std::numeric_limits<qint64>::min();
            for(const auto& v : perFile) {
                const qint64 t = v.value(key + QStringLiteral("@t")).toLongLong();
                if(!v.value(key).isEmpty() && t >= bestT) { bestT = t; best = v.value(key); }
            }
            out.insert(key, best);
            continue;
        }
        if(key.endsWith(QLatin1String("@t"))) continue;
        if(key == QLatin1String("ItemType") || key == QLatin1String("ItemTypeText")) {
            QStringList seen;
            for(const auto& v : perFile)
                if(!seen.contains(v.value(key))) seen << v.value(key);
            out.insert(key, seen.join(QStringLiteral("; ")));
            continue;
        }
        const QString first = perFile.front().value(key);
        bool same = true;
        for(const auto& v : perFile) same = same && v.value(key) == first;
        out.insert(key, same ? first : multipleValuesText());
    }
    return out;
}

// ------------------------------------------------------------------ formatting (pt-BR texts measured; numbers use '.' like Windows)
QString formatDuration(qint64 ms) {
    const qint64 s = (ms + 500) / 1000;
    return QStringLiteral("%1:%2:%3").arg(s / 3600, 2, 10, QLatin1Char('0')).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
}
QString formatKbps(qint64 bps) { return QStringLiteral("%1kbps").arg(qRound64(bps / 1000.0)); }
QString formatSampleRate(int hz) { return QStringLiteral("%1 kHz").arg(QString::number(hz / 1000.0, 'f', 3)); }
QString formatFrameRate(double fps) {
    return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "%1 quadros/segundo")).arg(QString::number(fps, 'f', 2));
}
QString formatChannels(int channels) {
    if(channels == 1) return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "1 (mono)"));
    if(channels == 2) return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "2 (estéreo)"));
    return QString::number(channels);
}
QString windowsAttributes(bool readOnly, bool hidden) {
    QString s;
    if(readOnly) s += QLatin1Char('R');
    if(hidden) s += QLatin1Char('H');
    return s;
}

namespace {
QString num(double v, int maxDecimals) {
    QString s = QString::number(v, 'f', maxDecimals);
    if(s.contains(QLatin1Char('.'))) {
        while(s.endsWith(QLatin1Char('0'))) s.chop(1);
        if(s.endsWith(QLatin1Char('.'))) s.chop(1);
    }
    return s;
}

// ------------------------------------------------------------------ bounded reads
QByteArray readHead(const QByteArray& path, qint64 max, qint64 offset = 0) {
    const int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
    if(fd < 0) return {};
    struct stat st{};
    if(::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { ::close(fd); return {}; }
    QByteArray out;
    out.resize(qMax<qint64>(0, qMin<qint64>(max, st.st_size - offset)));
    qint64 got = 0;
    while(got < out.size()) {
        const ssize_t r = ::pread(fd, out.data() + got, out.size() - got, offset + got);
        if(r < 0 && errno == EINTR) continue;
        if(r <= 0) break;
        got += r;
    }
    ::close(fd);
    out.truncate(got);
    return out;
}

// ------------------------------------------------------------------ TIFF / EXIF
struct Tiff {
    const QByteArray& d;
    qsizetype base;
    bool le = true;
    quint16 u16(qsizetype o) const {
        if(o < 0 || base + o + 2 > d.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(d.constData() + base + o);
        return le ? quint16(p[0] | p[1] << 8) : quint16(p[0] << 8 | p[1]);
    }
    quint32 u32(qsizetype o) const {
        if(o < 0 || base + o + 4 > d.size()) return 0;
        const auto* p = reinterpret_cast<const uchar*>(d.constData() + base + o);
        return le ? quint32(p[0] | p[1] << 8 | p[2] << 16 | quint32(p[3]) << 24) : quint32(quint32(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]);
    }
};
struct Tag { quint16 type = 0; quint32 count = 0; qsizetype valueOffset = 0; };
const int kTypeSize[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};

QHash<quint16, Tag> readIfd(const Tiff& t, quint32 off, int* entriesBudget) {
    QHash<quint16, Tag> tags;
    if(off == 0 || t.base + off + 2 > t.d.size()) return tags;
    const int n = t.u16(off);
    for(int i = 0; i < n && *entriesBudget > 0; ++i, --*entriesBudget) {
        const qsizetype e = off + 2 + i * 12;
        if(t.base + e + 12 > t.d.size()) break;
        Tag tag;
        tag.type = t.u16(e + 2);
        tag.count = t.u32(e + 4);
        if(tag.type == 0 || tag.type > 12 || tag.count > 65536) continue;
        const qint64 bytes = qint64(kTypeSize[tag.type]) * tag.count;
        tag.valueOffset = bytes <= 4 ? e + 8 : qsizetype(t.u32(e + 8));
        if(t.base + tag.valueOffset + bytes > t.d.size()) continue;
        tags.insert(t.u16(e), tag);
    }
    return tags;
}
QString tagString(const Tiff& t, const Tag& tag) {
    if(tag.type != 2 && tag.type != 7 && tag.type != 1) return {};
    QByteArray b = t.d.mid(t.base + tag.valueOffset, tag.count);
    const qsizetype z = b.indexOf('\0');
    if(z >= 0) b.truncate(z);
    return QString::fromUtf8(b).trimmed();
}
double tagReal(const Tiff& t, const Tag& tag, int index = 0) {
    switch(tag.type) {
    case 3: return t.u16(tag.valueOffset + index * 2);
    case 4: return t.u32(tag.valueOffset + index * 4);
    case 8: return qint16(t.u16(tag.valueOffset + index * 2));
    case 9: return qint32(t.u32(tag.valueOffset + index * 4));
    case 5: { const quint32 n = t.u32(tag.valueOffset + index * 8), dd = t.u32(tag.valueOffset + index * 8 + 4); return dd ? double(n) / dd : 0; }
    case 10: { const qint32 n = qint32(t.u32(tag.valueOffset + index * 8)), dd = qint32(t.u32(tag.valueOffset + index * 8 + 4)); return dd ? double(n) / dd : 0; }
    case 1: case 7: return uchar(t.d.at(t.base + tag.valueOffset + index));
    default: return 0;
    }
}
QString utf16Tag(const Tiff& t, const Tag& tag) {   // XP* tags: UTF-16LE in a BYTE array
    const QByteArray b = t.d.mid(t.base + tag.valueOffset, tag.count & ~1u);
    QString s = QString::fromUtf16(reinterpret_cast<const char16_t*>(b.constData()), b.size() / 2);
    const qsizetype z = s.indexOf(QChar(0));
    if(z >= 0) s.truncate(z);
    return s.trimmed();
}
QString exifDate(const QString& s) {   // "2024:05:17 14:23:05" -> the short date + time of the app ("17/05/2024 14:23")
    const QDateTime dt = QDateTime::fromString(s.left(19), QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    return dt.isValid() ? explorerShortDateTime(dt) : QString();
}

QString meteringText(int v) {
    switch(v) {
    case 1: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Média"));
    case 2: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Média ponderada no centro"));
    case 3: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Ponto único"));   // "Spot" (INFERRED; "Ponto" is the measured label of Music.Period)
    case 4: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Multiponto"));
    case 5: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Padrão"));
    case 6: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Parcial"));
    default: return QString::number(v);
    }
}
QString flashText(int v) {
    const bool fired = v & 1;
    const int mode = (v >> 3) & 3;
    if(mode == 2) return fired ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Flash, obrigatório"))
                               : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Sem flash, obrigatório"));
    if(mode == 3) return fired ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Flash, automático"))
                               : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Sem flash, automático"));
    if(mode == 1) return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Flash, obrigatório"));
    return fired ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Flash")) : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Sem flash"));
}
QString programText(int v) {
    switch(v) {
    case 1: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Manual"));
    case 2: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Normal"));
    case 3: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Prioridade de abertura"));
    case 4: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Prioridade do obturador"));
    default: return QString::number(v);
    }
}
QString levelText(int v) {   // contrast / saturation / sharpness: 0 normal, 1 low/soft, 2 high/hard
    switch(v) {
    case 0: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Normal"));
    case 1: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Baixa"));
    case 2: return trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Alta"));
    default: return QString::number(v);
    }
}

void parseTiff(const QByteArray& d, qsizetype base, Values& v, bool tiffFile) {
    if(base + 8 > d.size()) return;
    Tiff t{d, base};
    if(d.mid(base, 2) == "MM") t.le = false;
    else if(d.mid(base, 2) != "II") return;
    if(t.u16(2) != 42) return;
    int budget = 1024;   // a loop of IFDs or a huge directory cannot make this run long
    const auto ifd0 = readIfd(t, t.u32(4), &budget);
    auto str = [&](const QHash<quint16, Tag>& ifd, quint16 id) { return ifd.contains(id) ? tagString(t, ifd[id]) : QString(); };
    auto real = [&](const QHash<quint16, Tag>& ifd, quint16 id, bool* ok = nullptr) {
        if(ok) *ok = ifd.contains(id);
        return ifd.contains(id) ? tagReal(t, ifd[id]) : 0.0;
    };
    auto put = [&](const char* key, const QString& value) { if(!value.isEmpty()) v.insert(QLatin1String(key), value); };
    put("Title", str(ifd0, 0x010E));
    put("Subject", str(ifd0, 0x010E));   // measured: ImageDescription fills both Título and Assunto
    put("Photo.CameraManufacturer", str(ifd0, 0x010F));
    put("Photo.CameraModel", str(ifd0, 0x0110));
    put("ApplicationName", str(ifd0, 0x0131));
    put("Author", str(ifd0, 0x013B));
    put("Copyright", str(ifd0, 0x8298));
    if(ifd0.contains(0x9C9B)) put("Title", utf16Tag(t, ifd0[0x9C9B]));
    if(ifd0.contains(0x9C9C)) put("Comment", utf16Tag(t, ifd0[0x9C9C]));
    if(ifd0.contains(0x9C9D)) put("Author", utf16Tag(t, ifd0[0x9C9D]));
    if(ifd0.contains(0x9C9E)) put("Keywords", utf16Tag(t, ifd0[0x9C9E]));
    if(ifd0.contains(0x9C9F)) put("Subject", utf16Tag(t, ifd0[0x9C9F]));
    bool ok = false;
    const double rating = real(ifd0, 0x4746, &ok);
    if(ok) v.insert(QStringLiteral("Rating@stars"), QString::number(qBound(0, int(rating), 5)));
    double xr = real(ifd0, 0x011A, &ok);
    if(ok && xr > 0) put("Image.HorizontalResolution", QStringLiteral("%1 dpi").arg(num(xr, 0)));
    double yr = real(ifd0, 0x011B, &ok);
    if(ok && yr > 0) put("Image.VerticalResolution", QStringLiteral("%1 dpi").arg(num(yr, 0)));
    const double unit = real(ifd0, 0x0128, &ok);
    if(ok) put("Image.ResolutionUnit", QString::number(int(unit)));
    if(tiffFile) {
        const double comp = real(ifd0, 0x0103, &ok);
        if(ok) put("Image.Compression", int(comp) == 1 ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Não compactado")) : QString::number(int(comp)));
        const double photometric = real(ifd0, 0x0106, &ok);
        if(ok) put("Photo.PhotometricInterpretation", int(photometric) == 2 ? QStringLiteral("RGB") : QString::number(int(photometric)));
        const double w = real(ifd0, 0x0100, &ok), h = real(ifd0, 0x0101);
        if(ok && w > 0 && h > 0 && !v.contains(QStringLiteral("@w"))) { v.insert(QStringLiteral("@w"), QString::number(qint64(w))); v.insert(QStringLiteral("@h"), QString::number(qint64(h))); }
        if(ifd0.contains(0x0102)) {
            int bits = 0;
            const Tag& bt = ifd0[0x0102];
            for(quint32 i = 0; i < bt.count && i < 8; ++i) bits += int(tagReal(t, bt, int(i)));
            if(bits > 0) v.insert(QStringLiteral("@depth"), QString::number(bits));
        }
    }
    if(ifd0.contains(0x8769)) {
        const auto ex = readIfd(t, t.u32(ifd0[0x8769].valueOffset), &budget);
        put("Photo.DateTaken", exifDate(str(ex, 0x9003)));
        if(ex.contains(0x829D)) put("Photo.FNumber", QStringLiteral("f/%1").arg(num(real(ex, 0x829D), 1)));
        if(ex.contains(0x829A)) {
            const double e = real(ex, 0x829A);
            put("Photo.ExposureTime", e > 0 && e < 1 ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "%1 s")).arg(QStringLiteral("1/%1").arg(qRound(1 / e)))
                                                     : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "%1 s")).arg(num(e, 1)));
        }
        if(ex.contains(0x8827)) put("Photo.ISOSpeed", QStringLiteral("ISO-%1").arg(int(real(ex, 0x8827))));
        if(ex.contains(0x9204)) put("Photo.ExposureBias", trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "etapa %1")).arg(num(real(ex, 0x9204), 1)));
        if(ex.contains(0x920A)) put("Photo.FocalLength", QStringLiteral("%1 mm").arg(num(real(ex, 0x920A), 1)));
        if(ex.contains(0x9205)) put("Photo.MaxAperture", num(real(ex, 0x9205), 2));
        if(ex.contains(0x9207)) put("Photo.MeteringMode", meteringText(int(real(ex, 0x9207))));
        if(ex.contains(0x9206)) put("Photo.SubjectDistance", QStringLiteral("%1 M").arg(num(real(ex, 0x9206), 1)));
        if(ex.contains(0x9209)) put("Photo.Flash", flashText(int(real(ex, 0x9209))));
        if(ex.contains(0xA20B)) put("Photo.FlashEnergy", num(real(ex, 0xA20B), 1));
        if(ex.contains(0xA405)) put("Photo.FocalLengthInFilm", QString::number(int(real(ex, 0xA405))));
        put("Photo.LensManufacturer", str(ex, 0xA433));
        put("Photo.LensModel", str(ex, 0xA434));
        put("Photo.CameraSerialNumber", str(ex, 0xA431));
        put("Image.ImageID", str(ex, 0xA420));
        if(ex.contains(0xA408)) put("Photo.Contrast", levelText(int(real(ex, 0xA408))));
        if(ex.contains(0x9203)) put("Photo.Brightness", num(real(ex, 0x9203), 2));
        if(ex.contains(0x9208)) put("Photo.LightSource", QString::number(int(real(ex, 0x9208))));
        if(ex.contains(0x8822)) put("Photo.ExposureProgram", programText(int(real(ex, 0x8822))));
        if(ex.contains(0xA409)) put("Photo.Saturation", levelText(int(real(ex, 0xA409))));
        if(ex.contains(0xA40A)) put("Photo.Sharpness", levelText(int(real(ex, 0xA40A))));
        if(ex.contains(0xA403)) put("Photo.WhiteBalance", int(real(ex, 0xA403)) == 0 ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Automático"))
                                                                                  : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Manual")));
        if(ex.contains(0xA404)) put("Photo.DigitalZoom", num(real(ex, 0xA404), 1));
        if(ex.contains(0x9000)) put("Photo.EXIFVersion", tagString(t, ex[0x9000]).left(4));
        if(ex.contains(0xA001)) {
            const int cs = int(real(ex, 0xA001));
            put("Image.ColorSpace", cs == 1 ? QStringLiteral("sRGB") : cs == 0xFFFF ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Não calibrado")) : QString::number(cs));
        }
        if(ex.contains(0x9102)) put("Image.CompressedBitsPerPixel", num(real(ex, 0x9102), 2));
    }
    if(ifd0.contains(0x8825)) {
        const auto gps = readIfd(t, t.u32(ifd0[0x8825].valueOffset), &budget);
        auto dms = [&](quint16 id) {
            if(!gps.contains(id) || gps[id].count < 3) return QString();
            return QStringLiteral("%1; %2; %3").arg(num(tagReal(t, gps[id], 0), 6), num(tagReal(t, gps[id], 1), 6), num(tagReal(t, gps[id], 2), 6));
        };
        put("GPS.Latitude", dms(2));
        put("GPS.Longitude", dms(4));
        if(gps.contains(6)) put("GPS.Altitude", num(real(gps, 6), 3));
    }
}

void imageValues(const QByteArray& path, Kind kind, Values& v) {
    const QByteArray head = readHead(path, 256 * 1024);
    if(head.isEmpty()) return;
    QString ext_ = ext(QFile::decodeName(path));
    int depth = 0;
    QString hdpi, vdpi;
    if(head.startsWith("\xFF\xD8")) {   // JPEG: walk the markers up to the first SOF
        qsizetype o = 2;
        for(int guard = 0; guard < 64 && o + 4 <= head.size(); ++guard) {
            if(uchar(head[o]) != 0xFF) break;
            const uchar m = uchar(head[o + 1]);
            if(m == 0xD8 || (m >= 0xD0 && m <= 0xD7)) { o += 2; continue; }
            const int len = uchar(head[o + 2]) << 8 | uchar(head[o + 3]);
            if(len < 2) break;
            if(m == 0xE1 && head.mid(o + 4, 6) == QByteArray("Exif\0\0", 6)) parseTiff(head, o + 10, v, false);
            else if(m == 0xE0 && head.mid(o + 4, 5) == QByteArray("JFIF\0", 5) && o + 18 <= head.size()) {
                const int unit = uchar(head[o + 11]);
                const int xd = uchar(head[o + 12]) << 8 | uchar(head[o + 13]), yd = uchar(head[o + 14]) << 8 | uchar(head[o + 15]);
                if(unit == 1 && xd > 0) { hdpi = QStringLiteral("%1 dpi").arg(xd); vdpi = QStringLiteral("%1 dpi").arg(yd); }
                else if(unit == 2 && xd > 0) { hdpi = QStringLiteral("%1 dpi").arg(qRound(xd * 2.54)); vdpi = QStringLiteral("%1 dpi").arg(qRound(yd * 2.54)); }
            } else if((m >= 0xC0 && m <= 0xC3) || (m >= 0xC5 && m <= 0xC7) || (m >= 0xC9 && m <= 0xCB) || (m >= 0xCD && m <= 0xCF)) {
                if(o + 10 <= head.size()) depth = uchar(head[o + 4]) * uchar(head[o + 9]);
                break;
            }
            if(m == 0xDA) break;
            o += 2 + len;
        }
    } else if(head.startsWith("II*\0") || head.startsWith("MM\0*")) {
        parseTiff(head, 0, v, true);
        depth = v.take(QStringLiteral("@depth")).toInt();
    } else if(head.startsWith("\x89PNG")) {
        if(head.size() >= 33) {
            const int bits = uchar(head[24]), color = uchar(head[25]);
            const int channels = color == 0 ? 1 : color == 2 ? 3 : color == 3 ? 1 : color == 4 ? 2 : color == 6 ? 4 : 0;
            depth = bits * channels;
        }
        // pHYs (before IDAT); none: Windows reports 96 dpi (INFERRED from the WIC default)
        const qsizetype p = head.indexOf("pHYs");
        if(p > 0 && p + 13 <= head.size() && uchar(head[p + 12]) == 1) {
            auto be = [&](qsizetype q) { return quint32(uchar(head[q])) << 24 | uchar(head[q + 1]) << 16 | uchar(head[q + 2]) << 8 | uchar(head[q + 3]); };
            hdpi = QStringLiteral("%1 dpi").arg(qRound(be(p + 4) * 0.0254));
            vdpi = QStringLiteral("%1 dpi").arg(qRound(be(p + 8) * 0.0254));
        } else {
            hdpi = vdpi = QStringLiteral("96 dpi");
        }
        const qsizetype e = head.indexOf("eXIf");
        if(e > 0) parseTiff(head, e + 4, v, false);
    } else if(head.startsWith("GIF8")) {
        depth = 8;   // measured: a GIF is always 8
    } else if(head.startsWith("BM") && head.size() >= 30) {
        depth = uchar(head[28]) | uchar(head[29]) << 8;
    } else if(head.startsWith("RIFF") && head.mid(8, 4) == "WEBP") {
        const bool alpha = head.mid(12, 4) == "VP8L" || (head.mid(12, 4) == "VP8X" && head.size() > 20 && (uchar(head[20]) & 0x10));
        depth = alpha ? 32 : 24;
        hdpi = vdpi = QStringLiteral("72 dpi");   // measured for a WebP without metadata
    }
    // dimensions without decoding (QImageReader reads the header only)
    QSize size;
    if(v.contains(QStringLiteral("@w"))) size = QSize(v.take(QStringLiteral("@w")).toInt(), v.take(QStringLiteral("@h")).toInt());
    if(!size.isValid()) {
        QImageReader reader(QFile::decodeName(path));
        reader.setDecideFormatFromContent(true);
        size = reader.size();
        if(depth == 0 && reader.canRead()) {
            const QImage::Format f = reader.imageFormat();
            if(f != QImage::Format_Invalid) depth = QImage::toPixelFormat(f).bitsPerPixel();
        }
    }
    v.remove(QStringLiteral("@h"));
    if(size.isValid()) {
        v.insert(QStringLiteral("Image.Dimensions"), QStringLiteral("%1 x %2").arg(size.width()).arg(size.height()));
        v.insert(QStringLiteral("Image.HorizontalSize"), trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "%1 pixels")).arg(size.width()));
        v.insert(QStringLiteral("Image.VerticalSize"), trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "%1 pixels")).arg(size.height()));
    }
    if(depth > 0) v.insert(QStringLiteral("Image.BitDepth"), QString::number(depth));
    if(kind != Kind::BasicImage) {
        if(!v.contains(QStringLiteral("Image.HorizontalResolution")) && !hdpi.isEmpty()) v.insert(QStringLiteral("Image.HorizontalResolution"), hdpi);
        if(!v.contains(QStringLiteral("Image.VerticalResolution")) && !vdpi.isEmpty()) v.insert(QStringLiteral("Image.VerticalResolution"), vdpi);
    }
    Q_UNUSED(ext_);
}

// ------------------------------------------------------------------ external tools (argv, no shell; bounded output; killed on cancel / timeout)
QMutex g_toolMutex;
QHash<QString, QString> g_tools;            // the last PATH lookup of each tool
QHash<QString, quint64> g_toolsResolvedAt;  // ...and the dialog opening (g_toolGeneration) it was made for
QHash<QString, QString> g_toolOverrides;    // setToolPath(): a fixed answer instead of PATH
quint64 g_toolGeneration = 1;

QByteArray runTool(const QString& name, const QList<QByteArray>& args, const std::atomic<bool>& cancel, int timeoutMs = 4000, qint64 maxBytes = 512 * 1024) {
    const QByteArray program = QFile::encodeName(toolPath(name));
    if(program.isEmpty()) return {};
    int fds[2];
    if(::pipe2(fds, O_CLOEXEC) != 0) return {};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    QList<const char*> argv{program.constData()};
    for(const auto& a : args) argv << a.constData();
    argv << nullptr;
    pid_t pid = -1;
    const int err = ::posix_spawn(&pid, program.constData(), &fa, nullptr, const_cast<char* const*>(argv.data()), environ);
    posix_spawn_file_actions_destroy(&fa);
    ::close(fds[1]);
    if(err != 0) { ::close(fds[0]); return {}; }
    QByteArray out;
    const qint64 deadline = monotonicMs() + timeoutMs;
    bool killed = false;
    char buf[16384];
    for(;;) {
        if(cancel.load(std::memory_order_relaxed) || monotonicMs() > deadline) { killed = true; break; }
        pollfd pfd{fds[0], POLLIN, 0};
        const int pr = ::poll(&pfd, 1, 20);   // 20 ms slices: a cancel is seen within them
        if(pr < 0 && errno != EINTR) break;
        if(pr <= 0) continue;
        const ssize_t got = ::read(fds[0], buf, sizeof buf);
        if(got <= 0) break;
        out.append(buf, got);
        if(out.size() > maxBytes) { killed = true; out.clear(); break; }
    }
    ::close(fds[0]);
    if(killed) ::kill(pid, SIGKILL);
    int status = 0;
    while(::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if(killed) return {};
    return out;
}

QString tagOf(const QJsonObject& tags, std::initializer_list<const char*> names) {
    for(auto it = tags.begin(); it != tags.end(); ++it)
        for(const char* n : names)
            if(it.key().compare(QLatin1String(n), Qt::CaseInsensitive) == 0) return it.value().toString().trimmed();
    return {};
}

// ------------------------------------------------------------------ own media header parsers (no ffprobe needed)
// Bounded reads only (a few KB of headers, at most kMaxMoov of an MP4 'moov' box, 256 KB of a Matroska head, 64 KB of an Ogg tail);
// nothing is decoded. Each fills what its container states: length, frame size/rate, channels, sample rate (and the bit rate where Windows
// reports the overall one). Every offset comes from the file, so every read is bounds-checked (a corrupt file gives fewer rows, never a crash).
struct Bytes {
    const QByteArray& d;
    quint64 u(qsizetype o, int n, bool le = false) const {
        if(o < 0 || n <= 0 || o + n > d.size()) return 0;
        quint64 r = 0;
        for(int i = 0; i < n; ++i) r = le ? r | quint64(uchar(d[o + i])) << (8 * i) : (r << 8) | uchar(d[o + i]);
        return r;
    }
};
constexpr qint64 kMaxMoov = 16 * 1024 * 1024;

qint64 fileSize(const QByteArray& path) {
    struct stat st{};
    return ::stat(path.constData(), &st) == 0 && S_ISREG(st.st_mode) ? qint64(st.st_size) : -1;
}

void wavNative(const QByteArray& path, Values& v) {
    const QByteArray head = readHead(path, 4096);
    if(!(head.startsWith("RIFF") && head.mid(8, 4) == "WAVE")) return;
    Bytes b{head};
    qsizetype o = 12;
    quint32 byteRate = 0;
    for(int guard = 0; guard < 64 && o + 8 <= head.size(); ++guard) {
        const QByteArray id = head.mid(o, 4);
        const quint32 len = quint32(b.u(o + 4, 4, true));
        if(id == "fmt " && o + 24 <= head.size()) {
            const int ch = int(b.u(o + 10, 2, true));
            const quint32 rate = quint32(b.u(o + 12, 4, true));
            byteRate = quint32(b.u(o + 16, 4, true));
            const int bits = int(b.u(o + 22, 2, true));
            if(ch > 0) v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(ch));
            if(rate > 0) v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(int(rate)));
            if(bits > 0) v.insert(QStringLiteral("Audio.SampleSize"), QStringLiteral("%1 bit").arg(bits));
            if(byteRate > 0) v.insert(QStringLiteral("Audio.EncodingBitrate"), formatKbps(qint64(byteRate) * 8));
        } else if(id == "data") {
            if(byteRate > 0) v.insert(QStringLiteral("Media.Duration"), formatDuration(qint64(len) * 1000 / byteRate));
            break;
        }
        o += 8 + qsizetype(len) + (len & 1);
    }
}

// ISO BMFF (mp4/m4v/mov/m4a/3gp): top-level boxes are walked by their sizes (pread of 16 bytes each, a 1 GB 'mdat' is skipped, not read),
// then only 'moov' is read: mvhd (length), per trak: hdlr (vide/soun), tkhd (frame size), mdhd + stts (frame rate), stsd (channels, rate).
void mp4Native(const QByteArray& path, Values& v) {
    const qint64 size = fileSize(path);
    if(size < 16) return;
    qint64 off = 0;
    QByteArray moov;
    for(int guard = 0; guard < 64 && off + 8 <= size; ++guard) {
        const QByteArray h = readHead(path, 16, off);
        if(h.size() < 8) return;
        Bytes b{h};
        qint64 len = qint64(b.u(0, 4));
        int hdr = 8;
        if(len == 1) { len = qint64(b.u(8, 8)); hdr = 16; }
        else if(len == 0) len = size - off;
        if(len < hdr) return;
        if(guard == 0 && h.mid(4, 4) != "ftyp" && h.mid(4, 4) != "moov" && h.mid(4, 4) != "wide" && h.mid(4, 4) != "mdat" && h.mid(4, 4) != "free")
            return;   // not an ISO media file
        if(h.mid(4, 4) == "moov") {
            if(len - hdr > kMaxMoov) return;
            moov = readHead(path, len - hdr, off + hdr);
            break;
        }
        off += len;
    }
    if(moov.isEmpty()) return;
    Bytes m{moov};
    // children of [from, to): calls fn(type, contentStart, contentEnd)
    auto each = [&](qsizetype from, qsizetype to, const std::function<void(const QByteArray&, qsizetype, qsizetype)>& fn) {
        qsizetype o = from;
        for(int guard = 0; guard < 512 && o + 8 <= to; ++guard) {
            qint64 len = qint64(m.u(o, 4));
            int hdr = 8;
            if(len == 1) { len = qint64(m.u(o + 8, 8)); hdr = 16; }
            else if(len == 0) len = to - o;
            if(len < hdr || o + len > to) return;
            fn(moov.mid(o + 4, 4), o + hdr, o + len);
            o += len;
        }
    };
    double movieSeconds = 0;
    bool video = false, audio = false;
    each(0, moov.size(), [&](const QByteArray& t, qsizetype a, qsizetype z) {
        if(t == "mvhd" && z - a >= 32) {
            const int ver = int(m.u(a, 1));
            const quint64 scale = ver == 1 ? m.u(a + 20, 4) : m.u(a + 12, 4);
            const quint64 dur = ver == 1 ? m.u(a + 24, 8) : m.u(a + 16, 4);
            if(scale > 0) movieSeconds = double(dur) / double(scale);
        } else if(t == "trak") {
            QByteArray handler;
            double width = 0, height = 0, fps = 0;
            int channels = 0, rate = 0;
            each(a, z, [&](const QByteArray& t2, qsizetype a2, qsizetype z2) {
                if(t2 == "tkhd" && z2 - a2 >= 84) {
                    const qsizetype w = m.u(a2, 1) == 1 ? a2 + 88 : a2 + 76;
                    if(w + 8 <= z2) { width = m.u(w, 4) / 65536.0; height = m.u(w + 4, 4) / 65536.0; }
                } else if(t2 == "mdia") {
                    quint64 mdScale = 0, mdDur = 0;
                    each(a2, z2, [&](const QByteArray& t3, qsizetype a3, qsizetype z3) {
                        if(t3 == "mdhd" && z3 - a3 >= 24) {
                            const int ver = int(m.u(a3, 1));
                            mdScale = ver == 1 ? m.u(a3 + 20, 4) : m.u(a3 + 12, 4);
                            mdDur = ver == 1 ? m.u(a3 + 24, 8) : m.u(a3 + 16, 4);
                        } else if(t3 == "hdlr" && z3 - a3 >= 12) {
                            handler = moov.mid(a3 + 8, 4);
                        } else if(t3 == "minf") {
                            each(a3, z3, [&](const QByteArray& t4, qsizetype a4, qsizetype z4) {
                                if(t4 != "stbl") return;
                                each(a4, z4, [&](const QByteArray& t5, qsizetype a5, qsizetype z5) {
                                    if(t5 == "stsd" && z5 - a5 >= 8 + 36) {
                                        const qsizetype e = a5 + 8;   // first sample entry (size, type, 6 reserved, data ref index)
                                        if(handler == "soun") {
                                            channels = int(m.u(e + 24, 2));
                                            rate = int(m.u(e + 32, 2));   // 16.16 fixed point: the integer part
                                        }
                                    } else if(t5 == "stts" && z5 - a5 >= 8) {
                                        const quint64 n = m.u(a5 + 4, 4);
                                        quint64 frames = 0;
                                        for(quint64 i = 0; i < n && i < 100000 && a5 + 8 + qsizetype(i) * 8 + 8 <= z5; ++i) frames += m.u(a5 + 8 + qsizetype(i) * 8, 4);
                                        if(handler == "vide" && mdScale > 0 && mdDur > 0) fps = double(frames) * double(mdScale) / double(mdDur);
                                    }
                                });
                            });
                        }
                    });
                }
            });
            if(handler == "vide" && !video && width >= 1 && height >= 1) {
                video = true;
                v.insert(QStringLiteral("Video.FrameWidth"), QString::number(qRound(width)));
                v.insert(QStringLiteral("Video.FrameHeight"), QString::number(qRound(height)));
                if(fps > 0 && fps < 1000) v.insert(QStringLiteral("Video.FrameRate"), formatFrameRate(fps));
            } else if(handler == "soun" && !audio) {
                audio = true;
                if(channels > 0 && channels < 64) v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(channels));
                if(rate > 0) v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(rate));
            }
        }
    });
    if(movieSeconds > 0 && movieSeconds < 1e7) v.insert(QStringLiteral("Media.Duration"), formatDuration(qint64(movieSeconds * 1000)));
}

// Matroska / WebM: EBML elements of the head only (Segment > Info: TimecodeScale + Duration; Tracks > TrackEntry: type, DefaultDuration,
// Video PixelWidth/Height, Audio SamplingFrequency/Channels). Stops at the first Cluster.
void mkvNative(const QByteArray& path, Values& v) {
    const QByteArray d = readHead(path, 256 * 1024);
    Bytes b{d};
    if(b.u(0, 4) != 0x1A45DFA3) return;
    auto vint = [&](qsizetype o, bool keepMarker, int* len) -> quint64 {
        if(o >= d.size()) { *len = 0; return 0; }
        const uchar first = uchar(d[o]);
        int n = 1;
        while(n <= 8 && !(first & (0x80 >> (n - 1)))) ++n;
        if(n > 8 || o + n > d.size()) { *len = 0; return 0; }
        quint64 val = keepMarker ? first : (first & (0xFF >> n));
        for(int i = 1; i < n; ++i) val = (val << 8) | uchar(d[o + i]);
        *len = n;
        return val;
    };
    auto flt = [&](qsizetype o, qsizetype n) -> double {
        if(n == 4) { const quint32 x = quint32(b.u(o, 4)); float f; std::memcpy(&f, &x, 4); return f; }
        if(n == 8) { const quint64 x = b.u(o, 8); double f; std::memcpy(&f, &x, 8); return f; }
        return 0;
    };
    quint64 scale = 1000000;
    double duration = -1;
    bool video = false, audio = false;
    int budget = 4096;
    std::function<void(qsizetype, qsizetype, int)> walk = [&](qsizetype from, qsizetype to, int depth) {
        qsizetype o = from;
        while(o < to && --budget > 0) {
            int il = 0, sl = 0;
            const quint64 id = vint(o, true, &il);
            if(!il) return;
            quint64 size = vint(o + il, false, &sl);
            if(!sl) return;
            const qsizetype a = o + il + sl;
            const bool unknown = size == (quint64(1) << (7 * sl)) - 1;
            const qsizetype z = unknown || size > quint64(d.size()) ? d.size() : qMin<qsizetype>(d.size(), a + qsizetype(size));
            if(id == 0x1F43B675) return;   // Cluster: the head is over
            if(depth < 4 && (id == 0x18538067 || id == 0x1549A966 || id == 0x1654AE6B)) walk(a, z, depth + 1);
            else if(id == 0x2AD7B1) scale = b.u(a, int(qMin<qsizetype>(8, z - a)));
            else if(id == 0x4489) duration = flt(a, z - a);
            else if(id == 0xAE && depth < 4) {
                int type = 0, width = 0, height = 0, channels = 0;
                double rate = 0, fps = 0;
                qsizetype q = a;
                for(int g = 0; g < 256 && q < z; ++g) {
                    int l1 = 0, l2 = 0;
                    const quint64 cid = vint(q, true, &l1);
                    if(!l1) break;
                    const quint64 cs = vint(q + l1, false, &l2);
                    if(!l2) break;
                    const qsizetype ca = q + l1 + l2, cz = qMin<qsizetype>(z, ca + qsizetype(qMin<quint64>(cs, quint64(d.size()))));
                    if(cid == 0x83) type = int(b.u(ca, int(qMin<qsizetype>(8, cz - ca))));
                    else if(cid == 0x23E383) { const quint64 ns = b.u(ca, int(qMin<qsizetype>(8, cz - ca))); if(ns) fps = 1e9 / double(ns); }
                    else if(cid == 0xE0 || cid == 0xE1) {
                        qsizetype r = ca;
                        for(int h = 0; h < 64 && r < cz; ++h) {
                            int m1 = 0, m2 = 0;
                            const quint64 gid = vint(r, true, &m1);
                            if(!m1) break;
                            const quint64 gs = vint(r + m1, false, &m2);
                            if(!m2) break;
                            const qsizetype ga = r + m1 + m2, gn = qsizetype(qMin<quint64>(gs, 8));
                            if(gid == 0xB0) width = int(b.u(ga, int(gn)));
                            else if(gid == 0xBA) height = int(b.u(ga, int(gn)));
                            else if(gid == 0xB5) rate = flt(ga, gn);
                            else if(gid == 0x9F) channels = int(b.u(ga, int(gn)));
                            if(gs > quint64(d.size())) break;
                            r = ga + qsizetype(gs);
                        }
                    }
                    if(cs > quint64(d.size())) break;
                    q = ca + qsizetype(cs);
                }
                if(type == 1 && !video && width > 0 && height > 0) {
                    video = true;
                    v.insert(QStringLiteral("Video.FrameWidth"), QString::number(width));
                    v.insert(QStringLiteral("Video.FrameHeight"), QString::number(height));
                    if(fps > 0 && fps < 1000) v.insert(QStringLiteral("Video.FrameRate"), formatFrameRate(fps));
                } else if(type == 2 && !audio) {
                    audio = true;
                    if(channels > 0 && channels < 64) v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(channels));
                    if(rate >= 1 && rate < 1e7) v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(int(rate)));
                }
            }
            if(unknown || size > quint64(d.size()) || a + qsizetype(size) > d.size()) return;   // runs past the head: done (its children were walked above)
            o = a + qsizetype(size);
        }
    };
    int hl = 0, hs = 0;
    vint(0, true, &hl);
    const quint64 headerSize = vint(hl, false, &hs);
    if(!hs || headerSize > quint64(d.size())) return;
    walk(hl + hs + qsizetype(headerSize), d.size(), 0);
    if(duration > 0 && scale > 0) {
        const double ms = duration * double(scale) / 1e6;
        if(ms < 1e10) v.insert(QStringLiteral("Media.Duration"), formatDuration(qint64(ms)));
    }
}

// MP3: skip an ID3v2 tag, read the first frame header; Xing/Info or VBRI gives the frame count (exact length, average rate), else CBR.
void mp3Native(const QByteArray& path, Values& v) {
    const qint64 size = fileSize(path);
    QByteArray d = readHead(path, 64 * 1024);
    qint64 base = 0;
    if(d.startsWith("ID3") && d.size() >= 10) {
        const qint64 tag = (qint64(d[6] & 0x7F) << 21) | (qint64(d[7] & 0x7F) << 14) | (qint64(d[8] & 0x7F) << 7) | qint64(d[9] & 0x7F);
        base = 10 + tag + ((d[5] & 0x10) ? 10 : 0);
        d = readHead(path, 64 * 1024, base);
    }
    Bytes b{d};
    static const int kRates[3][16] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},     // MPEG-1 layer III
                                      {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0},       // MPEG-2/2.5 layer III
                                      {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0}}; // layer II (MPEG-1)
    static const int kHz[3] = {44100, 48000, 32000};
    for(qsizetype o = 0; o + 4 <= d.size() && o < 16384; ++o) {
        const quint32 h = quint32(b.u(o, 4));
        if((h & 0xFFE00000) != 0xFFE00000) continue;
        const int ver = (h >> 19) & 3, layer = (h >> 17) & 3, bri = (h >> 12) & 15, sri = (h >> 10) & 3, mode = (h >> 6) & 3;
        if(ver == 1 || layer == 0 || bri == 0 || bri == 15 || sri == 3) continue;
        const bool mpeg1 = ver == 3;
        const int table = layer == 1 ? (mpeg1 ? 0 : 1) : layer == 2 ? (mpeg1 ? 2 : 1) : -1;
        if(table < 0) continue;   // layer I: not handled
        const int kbps = kRates[table][bri];
        const int hz = kHz[sri] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
        const int channels = mode == 3 ? 1 : 2;
        const int samplesPerFrame = layer == 1 && !mpeg1 ? 576 : 1152;
        const qsizetype side = mpeg1 ? (channels == 1 ? 17 : 32) : (channels == 1 ? 9 : 17);
        qint64 frames = 0, bytes = 0;
        const qsizetype x = o + 4 + side;
        if(d.mid(x, 4) == "Xing" || d.mid(x, 4) == "Info") {
            const quint32 flags = quint32(b.u(x + 4, 4));
            qsizetype q = x + 8;
            if(flags & 1) { frames = qint64(b.u(q, 4)); q += 4; }
            if(flags & 2) bytes = qint64(b.u(q, 4));
        } else if(d.mid(o + 36, 4) == "VBRI") {
            bytes = qint64(b.u(o + 36 + 10, 4));
            frames = qint64(b.u(o + 36 + 14, 4));
        }
        double seconds = 0;
        qint64 avg = qint64(kbps) * 1000;
        if(frames > 0) {
            seconds = double(frames) * samplesPerFrame / hz;
            if(bytes > 0 && seconds > 0 && d.mid(x, 4) != "Info") avg = qint64(bytes * 8 / seconds);
        } else if(size > 0 && kbps > 0) {
            seconds = double(size - base - o) * 8 / (kbps * 1000.0);
        }
        v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(channels));
        v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(hz));
        if(avg > 0) v.insert(QStringLiteral("Audio.EncodingBitrate"), formatKbps(avg));
        if(seconds > 0 && seconds < 1e7) v.insert(QStringLiteral("Media.Duration"), formatDuration(qint64(seconds * 1000)));
        return;
    }
}

// FLAC: STREAMINFO (always the first metadata block). Windows shows the overall rate as the bit rate (measured 101kbps).
void flacNative(const QByteArray& path, Values& v) {
    QByteArray d = readHead(path, 64 * 1024);
    qsizetype o = 0;
    if(d.startsWith("ID3") && d.size() >= 10) o = 10 + ((d[6] & 0x7F) << 21 | (d[7] & 0x7F) << 14 | (d[8] & 0x7F) << 7 | (d[9] & 0x7F));
    if(d.mid(o, 4) != "fLaC" || (d.size() < o + 8 + 34) || (uchar(d[o + 4]) & 0x7F) != 0) return;
    Bytes b{d};
    const qsizetype s = o + 8;
    const quint64 x = b.u(s + 10, 8);
    const int rate = int(x >> 44), channels = int((x >> 41) & 7) + 1, bits = int((x >> 36) & 31) + 1;
    const quint64 total = x & 0xFFFFFFFFFULL;
    if(rate <= 0) return;
    v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(channels));
    v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(rate));
    v.insert(QStringLiteral("Audio.SampleSize"), QStringLiteral("%1 bit").arg(bits));
    if(total > 0) {
        const double seconds = double(total) / rate;
        v.insert(QStringLiteral("Media.Duration"), formatDuration(qint64(seconds * 1000)));
        const qint64 size = fileSize(path);
        if(size > 0) v.insert(QStringLiteral("Audio.EncodingBitrate"), formatKbps(qint64(size * 8 / seconds)));
    }
}

// Ogg Vorbis / Opus: the identification header of the first page; the length is the granule position of the last page (read from the tail).
void oggNative(const QByteArray& path, Values& v) {
    const QByteArray d = readHead(path, 4096);
    if(!d.startsWith("OggS") || d.size() < 28) return;
    Bytes b{d};
    const int segs = uchar(d[26]);
    const qsizetype p = 27 + segs;
    int rate = 0, channels = 0, preSkip = 0;
    if(d.mid(p, 7) == QByteArray("\x01vorbis", 7) && p + 16 <= d.size()) {
        channels = uchar(d[p + 11]);
        rate = int(b.u(p + 12, 4, true));
    } else if(d.mid(p, 8) == "OpusHead" && p + 16 <= d.size()) {
        channels = uchar(d[p + 9]);
        preSkip = int(b.u(p + 10, 2, true));
        rate = 48000;   // Opus always decodes at 48 kHz (measured: "48.000 kHz")
    } else {
        return;
    }
    if(channels > 0) v.insert(QStringLiteral("Audio.ChannelCount"), formatChannels(channels));
    if(rate > 0) v.insert(QStringLiteral("Audio.SampleRate"), formatSampleRate(rate));
    const qint64 size = fileSize(path);
    if(size <= 0 || rate <= 0) return;
    const qint64 from = qMax<qint64>(0, size - 65536);
    const QByteArray tail = readHead(path, size - from, from);
    const qsizetype last = tail.lastIndexOf("OggS");
    if(last < 0 || last + 14 > tail.size()) return;
    Bytes t{tail};
    const qint64 granule = qint64(t.u(last + 6, 8, true));
    if(granule > preSkip) v.insert(QStringLiteral("Media.Duration"), formatDuration((granule - preSkip) * 1000 / rate));
}

void nativeMediaValues(const QByteArray& path, Values& v) {
    const QByteArray head = readHead(path, 12);
    if(head.size() < 12) return;
    if(head.startsWith("RIFF") && head.mid(8, 4) == "WAVE") wavNative(path, v);
    else if(head.mid(4, 4) == "ftyp" || head.mid(4, 4) == "moov" || head.mid(4, 4) == "wide" || head.mid(4, 4) == "mdat" || head.mid(4, 4) == "free") mp4Native(path, v);
    else if(head.startsWith("\x1A\x45\xDF\xA3")) mkvNative(path, v);
    else if(head.startsWith("OggS")) oggNative(path, v);
    else if(head.startsWith("fLaC")) flacNative(path, v);
    else if(head.startsWith("ID3")) { flacNative(path, v); if(v.isEmpty()) mp3Native(path, v); }
    else if(uchar(head[0]) == 0xFF && (uchar(head[1]) & 0xE0) == 0xE0) mp3Native(path, v);
}

void mediaValues(const QByteArray& path, Kind kind, Values& v, const std::atomic<bool>& cancel) {
    const QString e = ext(QFile::decodeName(path));
    auto put = [&](const char* key, const QString& value) { if(!value.isEmpty()) v.insert(QLatin1String(key), value); };
    nativeMediaValues(path, v);   // own header parsers first (no tool needed); ffprobe, when installed, refines and adds the rest
    const QByteArray json = runTool(QStringLiteral("ffprobe"), {"-v", "quiet", "-print_format", "json", "-show_format", "-show_streams", path}, cancel);
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if(!root.isEmpty()) {
        const QJsonObject format = root.value(QLatin1String("format")).toObject();
        QJsonObject tags = format.value(QLatin1String("tags")).toObject();
        const double duration = format.value(QLatin1String("duration")).toString().toDouble();
        if(duration > 0) put("Media.Duration", formatDuration(qint64(duration * 1000)));
        qint64 videoRate = 0, audioRate = 0;
        bool haveVideo = false, haveAudio = false;
        for(const auto& sv : root.value(QLatin1String("streams")).toArray()) {
            const QJsonObject s = sv.toObject();
            const QString type = s.value(QLatin1String("codec_type")).toString();
            const QJsonObject disp = s.value(QLatin1String("disposition")).toObject();
            if(type == QLatin1String("video") && !haveVideo && disp.value(QLatin1String("attached_pic")).toInt() == 0) {
                haveVideo = true;
                put("Video.FrameWidth", QString::number(s.value(QLatin1String("width")).toInt()));
                put("Video.FrameHeight", QString::number(s.value(QLatin1String("height")).toInt()));
                videoRate = s.value(QLatin1String("bit_rate")).toString().toLongLong();
                if(videoRate > 0) put("Video.EncodingBitrate", formatKbps(videoRate));
                const QStringList fr = s.value(QLatin1String("avg_frame_rate")).toString().split(QLatin1Char('/'));
                if(fr.size() == 2 && fr[1].toDouble() > 0 && fr[0].toDouble() > 0) put("Video.FrameRate", formatFrameRate(fr[0].toDouble() / fr[1].toDouble()));
            } else if(type == QLatin1String("audio") && !haveAudio) {
                haveAudio = true;
                audioRate = s.value(QLatin1String("bit_rate")).toString().toLongLong();
                const int ch = s.value(QLatin1String("channels")).toInt();
                if(ch > 0) put("Audio.ChannelCount", formatChannels(ch));
                const int sr = s.value(QLatin1String("sample_rate")).toString().toInt();
                if(sr > 0) put("Audio.SampleRate", formatSampleRate(sr));
                const int bits = s.value(QLatin1String("bits_per_sample")).toInt();
                if(bits > 0) put("Audio.SampleSize", QStringLiteral("%1 bit").arg(bits));
                if(tags.isEmpty()) tags = s.value(QLatin1String("tags")).toObject();   // Ogg/Opus keep the comments on the stream
            }
        }
        const qint64 total = format.value(QLatin1String("bit_rate")).toString().toLongLong();
        if(!haveVideo && audioRate <= 0) audioRate = total;   // FLAC/WAV: the overall rate (measured: 101kbps FLAC, 1411kbps WAV)
        if(haveAudio && audioRate > 0) put("Audio.EncodingBitrate", formatKbps(audioRate));
        if(haveVideo) put("Video.TotalBitrate", formatKbps(videoRate > 0 && audioRate > 0 ? videoRate + audioRate : total));
        put("Title", tagOf(tags, {"title"}));
        put("Comment", tagOf(tags, {"comment", "description"}));
        put("Music.Artist", tagOf(tags, {"artist"}));
        put("Music.AlbumArtist", tagOf(tags, {"album_artist", "albumartist"}));
        put("Music.AlbumTitle", tagOf(tags, {"album"}));
        const QString year = tagOf(tags, {"date", "year", "creation_year"}).left(4);
        if(year.size() == 4 && year.at(0).isDigit()) {
            put("Media.Year", year);
            if(kind == Kind::Flac) put("Media.DateReleased", year);
        }
        put("Music.TrackNumber", tagOf(tags, {"track", "tracknumber"}).section(QLatin1Char('/'), 0, 0));
        put("Music.Genre", tagOf(tags, {"genre"}));
        put("Music.Composer", tagOf(tags, {"composer"}));
        put("Music.Conductor", tagOf(tags, {"conductor", "TPE3"}));
        put("Music.PartOfSet", tagOf(tags, {"disc", "discnumber"}));
        put("Media.Publisher", tagOf(tags, {"publisher", "label", "organization"}));
        put("Copyright", tagOf(tags, {"copyright"}));
        put("Music.BeatsPerMinute", tagOf(tags, {"TBPM", "bpm"}));
        put("Music.InitialKey", tagOf(tags, {"TKEY", "initialkey"}));
        put("Music.Mood", tagOf(tags, {"mood", "TMOO"}));
        put("Media.SubTitle", tagOf(tags, {"subtitle", "TIT3"}));
        put("Media.EncodedBy", tagOf(tags, {"encoded_by", "TENC"}));
        if(kind == Kind::Flac || kind == Kind::Ogg) put("Media.EncodedBy", tagOf(tags, {"encoder"}));
        put("Keywords", tagOf(tags, {"keywords"}));
    }
    // measured: the Media Foundation handler (mp3, m4a, wma, mp4, mov) reports "Protegido: Não"
    static const QStringList mf{QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("wma"), QStringLiteral("aac"), QStringLiteral("mp4"),
                                QStringLiteral("m4v"), QStringLiteral("mov"), QStringLiteral("3gp"), QStringLiteral("wmv")};
    if(mf.contains(e)) put("DRM.IsProtected", trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Não")));
}

// ------------------------------------------------------------------ documents
QString isoDate(const QString& s) {
    QDateTime dt = QDateTime::fromString(s.trimmed(), Qt::ISODate);
    if(!dt.isValid()) dt = QDateTime::fromString(s.trimmed().left(19), QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    return dt.isValid() ? explorerShortDateTime(dt.toLocalTime()) : QString();
}

void xmlValues(const QByteArray& xml, Values& v, bool odf) {
    QXmlStreamReader r(xml);
    auto put = [&](const char* key, const QString& value) { if(!value.trimmed().isEmpty() && !v.contains(QLatin1String(key))) v.insert(QLatin1String(key), value.trimmed()); };
    int guard = 0;
    while(!r.atEnd() && ++guard < 20000) {
        if(r.readNext() != QXmlStreamReader::StartElement) continue;
        const QString n = r.name().toString();
        const QString ns = r.namespaceUri().toString();
        if(odf && n == QLatin1String("document-statistic")) {
            const auto a = r.attributes();
            put("Document.PageCount", a.value(QLatin1String("meta:page-count")).toString());
            put("Document.WordCount", a.value(QLatin1String("meta:word-count")).toString());
            put("Document.CharacterCount", a.value(QLatin1String("meta:character-count")).toString());
            put("Document.ParagraphCount", a.value(QLatin1String("meta:paragraph-count")).toString());
            continue;
        }
        static const QStringList leaves{QStringLiteral("title"), QStringLiteral("subject"), QStringLiteral("keywords"), QStringLiteral("keyword"),
                                        QStringLiteral("description"), QStringLiteral("category"), QStringLiteral("contentStatus"),
                                        QStringLiteral("lastModifiedBy"), QStringLiteral("revision"), QStringLiteral("editing-cycles"),
                                        QStringLiteral("created"), QStringLiteral("creation-date"), QStringLiteral("modified"), QStringLiteral("date"),
                                        QStringLiteral("initial-creator"), QStringLiteral("creator"), QStringLiteral("generator"),
                                        QStringLiteral("Application"), QStringLiteral("Company"), QStringLiteral("Manager"), QStringLiteral("Template"),
                                        QStringLiteral("Pages"), QStringLiteral("Words"), QStringLiteral("Characters"), QStringLiteral("Lines"),
                                        QStringLiteral("Paragraphs"), QStringLiteral("Slides"), QStringLiteral("Notes"), QStringLiteral("HiddenSlides"),
                                        QStringLiteral("PresentationFormat"), QStringLiteral("TotalTime")};
        if(!leaves.contains(n)) continue;   // containers (the root, office:meta, vectors) are walked into, never read whole
        const QString text = r.readElementText(QXmlStreamReader::SkipChildElements);
        if(n == QLatin1String("title")) put("Title", text);
        else if(n == QLatin1String("subject")) put("Subject", text);
        else if(n == QLatin1String("keywords") || n == QLatin1String("keyword")) put("Keywords", text);
        else if(n == QLatin1String("description")) put("Comment", text);
        else if(n == QLatin1String("category")) put("Category", text);
        else if(n == QLatin1String("contentStatus")) put("ContentStatus", text);
        else if(n == QLatin1String("lastModifiedBy")) put("Document.LastAuthor", text);
        else if(n == QLatin1String("revision") || n == QLatin1String("editing-cycles")) put("Document.RevisionNumber", text);
        else if(n == QLatin1String("created") || n == QLatin1String("creation-date")) put("Document.DateCreated", isoDate(text));
        else if(n == QLatin1String("modified") || (odf && n == QLatin1String("date"))) put("Document.DateSaved", isoDate(text));
        else if(n == QLatin1String("initial-creator")) put("Author", text);
        else if(n == QLatin1String("creator")) { if(odf) put("Document.LastAuthor", text); else put("Author", text); }
        else if(n == QLatin1String("generator") || n == QLatin1String("Application")) put("ApplicationName", text);
        else if(n == QLatin1String("Company")) put("Company", text);
        else if(n == QLatin1String("Manager")) put("Document.Manager", text);
        else if(n == QLatin1String("Template")) put("Document.Template", text);
        else if(n == QLatin1String("Pages")) put("Document.PageCount", text);
        else if(n == QLatin1String("Words")) put("Document.WordCount", text);
        else if(n == QLatin1String("Characters")) put("Document.CharacterCount", text);
        else if(n == QLatin1String("Lines")) put("Document.LineCount", text);
        else if(n == QLatin1String("Paragraphs")) put("Document.ParagraphCount", text);
        else if(n == QLatin1String("Slides")) put("Document.SlideCount", text);
        else if(n == QLatin1String("Notes")) put("Document.NoteCount", text);
        else if(n == QLatin1String("HiddenSlides")) put("Document.HiddenSlideCount", text);
        else if(n == QLatin1String("PresentationFormat")) put("Document.PresentationFormat", text);
        else if(n == QLatin1String("TotalTime") && text.toInt() > 0) put("Document.TotalEditingTime", formatDuration(qint64(text.toInt()) * 60000));
        Q_UNUSED(ns);
    }
}

void zipDocValues(const QByteArray& path, bool odf, Values& v) {
    const QByteArray magic = readHead(path, 4);
    if(magic != QByteArray("PK\x03\x04", 4)) return;
    QZipReader zip(QFile::decodeName(path), QIODevice::ReadOnly);
    if(zip.status() != QZipReader::NoError) return;
    const auto entries = zip.fileInfoList();
    for(const auto& e : entries) {
        const bool want = odf ? e.filePath == QLatin1String("meta.xml")
                              : (e.filePath == QLatin1String("docProps/core.xml") || e.filePath == QLatin1String("docProps/app.xml"));
        if(!want || !e.isFile || e.size > 1024 * 1024) continue;   // a part this big (or a lie in the directory) is not inflated
        xmlValues(zip.fileData(e.filePath), v, odf);
    }
}

void pdfValues(const QByteArray& path, Values& v, const std::atomic<bool>& cancel) {
    const QByteArray out = runTool(QStringLiteral("pdfinfo"), {"-isodates", "-enc", "UTF-8", path}, cancel);
    auto put = [&](const char* key, const QString& value) { if(!value.isEmpty()) v.insert(QLatin1String(key), value); };
    for(const QByteArray& raw : out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        const qsizetype c = line.indexOf(QLatin1Char(':'));
        if(c <= 0) continue;
        const QString k = line.left(c), val = line.mid(c + 1).trimmed();
        if(k == QLatin1String("Title")) put("Title", val);
        else if(k == QLatin1String("Subject")) put("Subject", val);
        else if(k == QLatin1String("Author")) put("Author", val);
        else if(k == QLatin1String("Keywords")) put("Keywords", val);
        else if(k == QLatin1String("Creator")) put("ApplicationName", val);
        else if(k == QLatin1String("CreationDate")) put("Document.DateCreated", isoDate(val));
        else if(k == QLatin1String("ModDate")) put("Document.DateSaved", isoDate(val));
        else if(k == QLatin1String("Pages")) put("Document.PageCount", val);
    }
}

// ------------------------------------------------------------------ TrueType / OpenType name table
void fontValues(const QByteArray& path, Values& v) {
    QByteArray d = readHead(path, 64 * 1024);
    if(d.size() < 12) return;
    auto be16 = [&](qsizetype o) -> quint32 { return o + 2 <= d.size() ? quint32(uchar(d[o]) << 8 | uchar(d[o + 1])) : 0; };
    auto be32 = [&](qsizetype o) -> quint32 { return o + 4 <= d.size() ? (be16(o) << 16 | be16(o + 2)) : 0; };
    qsizetype dir = 0;
    if(d.startsWith("ttcf")) dir = be32(12);
    const int tables = int(be16(dir + 4));
    quint32 nameOff = 0, nameLen = 0, os2Off = 0;
    for(int i = 0; i < tables && i < 64; ++i) {
        const qsizetype e = dir + 12 + i * 16;
        const QByteArray tag = d.mid(e, 4);
        if(tag == "name") { nameOff = be32(e + 8); nameLen = be32(e + 12); }
        else if(tag == "OS/2") os2Off = be32(e + 8);
    }
    if(os2Off) {
        const QByteArray os2 = readHead(path, 16, os2Off);
        if(os2.size() >= 10) {
            const int fsType = (uchar(os2[8]) << 8 | uchar(os2[9])) & 0xF;
            v.insert(QStringLiteral("Fonts.FontEmbeddability"),
                     fsType == 0 ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Instalável"))
                     : (fsType & 8) ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Editável"))
                     : (fsType & 4) ? trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Visualizar/Imprimir"))
                                    : trc(QT_TRANSLATE_NOOP("PCManFM::ExplorerProperties", "Restrita")));
        }
    }
    if(!nameOff || nameLen < 6 || nameLen > 512 * 1024) return;
    d = readHead(path, nameLen, nameOff);
    const int count = int(be16(2)), strings = int(be16(4));
    QHash<int, QString> best;
    QHash<int, int> score;
    for(int i = 0; i < count && i < 1024; ++i) {
        const qsizetype r = 6 + i * 12;
        const int platform = int(be16(r)), lang = int(be16(r + 4)), id = int(be16(r + 6)), len = int(be16(r + 8)), off = int(be16(r + 10));
        if(strings + off + len > d.size()) continue;
        const QByteArray raw = d.mid(strings + off, len);
        QString s;
        int sc = 0;
        if(platform == 3 || platform == 0) {
            QString u;
            for(int k = 0; k + 1 < raw.size(); k += 2) u += QChar(char16_t(uchar(raw[k]) << 8 | uchar(raw[k + 1])));
            s = u;
            sc = platform == 3 && lang == 0x409 ? 3 : 2;
        } else if(platform == 1 && lang == 0) {
            s = QString::fromLatin1(raw);
            sc = 1;
        }
        if(!s.isEmpty() && sc > score.value(id)) { best[id] = s.trimmed(); score[id] = sc; }
    }
    auto put = [&](const char* key, const QString& value) { if(!value.isEmpty()) v.insert(QLatin1String(key), value); };
    put("Title", best.value(4));
    put("Company", best.value(8));
    QString version = best.value(5);
    if(version.startsWith(QLatin1String("Version "), Qt::CaseInsensitive)) version = version.mid(8);
    put("FileVersion", version.section(QLatin1Char(';'), 0, 0).trimmed());
    put("Author", best.value(9));
    put("Copyright", best.value(0));
    put("Trademarks", best.value(7));
    put("FileDescription", best.value(10));
    put("DRM.Description", best.value(13));
}

std::atomic<int> g_delayMs{0};
std::atomic<int> g_workers{0};
}  // namespace

// A tool installed (or removed) while the app runs is seen at the next opening of a Properties dialog: the PATH lookup is made again, once
// per tool, for each Run (the dialog's details pass), on the worker thread. It used to be made once for the life of the process, so
// installing ffmpeg with the app open showed no tags/rates until a restart. Cost: one stat() per PATH entry per tool and opening.
QString toolPath(const QString& name) {
    QMutexLocker lock(&g_toolMutex);
    const auto pinned = g_toolOverrides.constFind(name);
    if(pinned != g_toolOverrides.constEnd()) return pinned.value();
    if(g_toolsResolvedAt.value(name) != g_toolGeneration) {
        g_tools.insert(name, QStandardPaths::findExecutable(name));
        g_toolsResolvedAt.insert(name, g_toolGeneration);
    }
    return g_tools.value(name);
}
void setToolPath(const QString& name, const QString& path) {
    QMutexLocker lock(&g_toolMutex);
    g_toolOverrides.insert(name, path);
}
void resetToolPath(const QString& name) {
    QMutexLocker lock(&g_toolMutex);
    g_toolOverrides.remove(name);
    g_toolsResolvedAt.remove(name);
}
void forgetResolvedTools() {
    QMutexLocker lock(&g_toolMutex);
    ++g_toolGeneration;
}

Values extract(const QByteArray& path, Kind kind, const std::atomic<bool>& cancel) {
    Values v;
    switch(kind) {
    case Kind::Photo: case Kind::Png: case Kind::BasicImage: imageValues(path, kind, v); break;
    case Kind::Video: case Kind::Avi: case Kind::Mp3: case Kind::Flac: case Kind::Music: case Kind::Wav: case Kind::Ogg: case Kind::Opus:
        mediaValues(path, kind, v, cancel); break;
    case Kind::Office: zipDocValues(path, false, v); break;
    case Kind::OpenDocument: zipDocValues(path, true, v); break;
    case Kind::Pdf: pdfValues(path, v, cancel); break;
    case Kind::Font: fontValues(path, v); break;
    case Kind::Generic: case Kind::Program: case Kind::Zip: break;
    }
    return v;
}

// ------------------------------------------------------------------ the asynchronous run
struct Run::State {
    QMutex mutex;
    QObject* receiver = nullptr;   // cleared by cancel() under the mutex: the worker posts only while it is set
    Done done;
    std::atomic<bool> cancelled{false};
    QList<QByteArray> paths;
    QList<Kind> kinds;
};

namespace {
void* worker(void* arg) {
    auto* holder = static_cast<std::shared_ptr<Run::State>*>(arg);
    std::shared_ptr<Run::State> s = *holder;
    delete holder;
    ::setpriority(PRIO_PROCESS, 0, 10);   // Linux: this thread only (old single-core machines keep the GUI first)
    QList<Values> results;
    for(qsizetype i = 0; i < s->paths.size() && !s->cancelled.load(); ++i) {
        for(int waited = 0; waited < g_delayMs.load() && !s->cancelled.load(); waited += 10) ::usleep(10000);
        if(s->cancelled.load()) break;
        results << extract(s->paths[i], s->kinds.value(i), s->cancelled);
    }
    {
        QMutexLocker lock(&s->mutex);
        if(s->receiver && !s->cancelled.load()) {
            auto done = s->done;
            QMetaObject::invokeMethod(s->receiver, [done, results] { done(results); }, Qt::QueuedConnection);
        }
    }
    g_workers.fetch_sub(1);
    return nullptr;
}
}  // namespace

std::shared_ptr<Run> Run::start(const QList<QByteArray>& paths, const QList<Kind>& kinds, QObject* receiver, Done done) {
    forgetResolvedTools();   // the worker looks ffprobe/pdfinfo up again (at most once each) for this opening
    auto run = std::shared_ptr<Run>(new Run);
    run->state_ = std::make_shared<State>();
    run->state_->receiver = receiver;
    run->state_->done = std::move(done);
    run->state_->paths = paths;
    run->state_->kinds = kinds;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    auto* arg = new std::shared_ptr<State>(run->state_);
    g_workers.fetch_add(1);
    pthread_t th;
    const bool ok = ::pthread_create(&th, &attr, worker, arg) == 0;
    pthread_attr_destroy(&attr);
    if(!ok) { delete arg; g_workers.fetch_sub(1); run->state_->receiver = nullptr; }
    return run;
}

void Run::cancel() {
    if(!state_) return;
    state_->cancelled.store(true);
    QMutexLocker lock(&state_->mutex);
    state_->receiver = nullptr;
}

Run::~Run() { cancel(); }

#ifdef EXPLORER_TEST_HOOKS
void setExtractionDelayForTests(int ms) { g_delayMs.store(ms); }
int runningWorkersForTests() { return g_workers.load(); }
#endif

}  // namespace ExplorerFileDetails
}  // namespace PCManFM
