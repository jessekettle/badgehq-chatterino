#include "widgets/dialogs/PaintPicker.hpp"

#include "Application.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "providers/seventv/paints/Paint.hpp"
#include "providers/seventv/SeventvPaints.hpp"
#include "singletons/WindowManager.hpp"
#include "widgets/dialogs/UserPaintsView.hpp"

#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QSet>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>
#include <vector>

namespace chatterino {

using namespace Qt::Literals::StringLiterals;

namespace {

constexpr int ID_ROLE = Qt::UserRole;

struct PaintName {
    QString id;
    QString name;
};

/// Kept until the app closes
std::vector<PaintName> &allPaints()
{
    static std::vector<PaintName> paints;
    return paints;
}

/// Draws each name in its paint, and loads paints as they scroll into view
class PaintDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const auto id = index.data(ID_ROLE).toString();
        if (id.isEmpty())
        {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        if (option.state & QStyle::State_Selected)
        {
            // the full highlight colour drowns out the paint
            auto color = option.palette.color(QPalette::Text);
            color.setAlpha(45);
            painter->fillRect(option.rect, color);
        }
        auto *paints = getApp()->getSeventvPaints();
        const auto paint = paints->getPaintByID(id);
        if (!paint && !this->asked_.contains(id))
        {
            this->asked_.insert(id);
            paints->loadPaintsByID({id});
        }
        const auto rect = option.rect.adjusted(1, 0, -1, 0);
        painter->drawPixmap(
            rect.topLeft(),
            paintedName(index.data().toString(), paint.get(), option.font,
                        option.palette.color(QPalette::Text), rect.size(),
                        painter->device()->devicePixelRatioF()));
    }

private:
    mutable QSet<QString> asked_;
};

}  // namespace

PaintPicker::PaintPicker(QString selected,
                         std::function<void(const QString &)> picked,
                         QWidget *parent)
    : BasePopup(
          {
              BaseWindow::EnableCustomFrame,
              BaseWindow::DisableLayoutSave,
              BaseWindow::BoundsCheckOnShow,
              BaseWindow::UseSettingsStylesheet,
          },
          parent)
    , selected_(std::move(selected))
    , picked_(std::move(picked))
{
    this->setWindowTitle(u"BadgeHQ Chatterino - Choose paint"_s);
    this->setAttribute(Qt::WA_DeleteOnClose);

    auto *layout = new QVBoxLayout(this->getLayoutContainer());
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *search = new QLineEdit;
    search->setPlaceholderText("Search");
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    this->list_ = new QListWidget;
    this->list_->setUniformItemSizes(true);
    this->list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->list_->setItemDelegate(new PaintDelegate(this->list_));
    layout->addWidget(this->list_, 1);

    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    QObject::connect(search, &QLineEdit::textChanged, this,
                     &PaintPicker::filter);
    QObject::connect(search, &QLineEdit::returnPressed, this,
                     &PaintPicker::accept);
    QObject::connect(this->list_, &QListWidget::itemActivated, this,
                     &PaintPicker::accept);
    QObject::connect(buttons, &QDialogButtonBox::accepted, this,
                     &PaintPicker::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, this,
                     &QWidget::close);

    // paints and their pictures come in later, and some of them move
    const auto repaint = [this] {
        this->list_->viewport()->update();
    };
    this->signalHolder_.managedConnect(
        getApp()->getSeventvPaints()->paintLoadStatusChanged,
        [repaint](const QString &, SeventvPaintLoadStatus) {
            repaint();
        });
    this->signalHolder_.managedConnect(getApp()->getWindows()->layoutRequested,
                                       [repaint](Channel *) {
                                           repaint();
                                       });
    this->signalHolder_.managedConnect(
        getApp()->getWindows()->gifRepaintRequested, repaint);

    this->resize(qRound(300 * this->scale()), qRound(420 * this->scale()));
    search->setFocus();
    this->load();
}

void PaintPicker::load()
{
    if (!allPaints().empty())
    {
        this->fill();
        return;
    }

    this->list_->addItem("Loading...");
    const auto failed = [this] {
        this->list_->clear();
        this->list_->addItem("Couldn't load paints from 7TV.");
    };
    NetworkRequest(u"https://7tv.io/v4/gql"_s, NetworkRequestType::Post)
        .json(QJsonObject{{"query", "{ paints { paints { id name } } }"}})
        .timeout(15000)
        .caller(this)
        .onSuccess([this, failed](const NetworkResult &result) {
            const auto data = result.parseJson()["data"_L1].toObject();
            const auto list =
                data["paints"_L1].toObject()["paints"_L1].toArray();
            auto &paints = allPaints();
            paints.clear();
            for (const auto &value : list)
            {
                const auto paint = value.toObject();
                PaintName entry{.id = paint["id"_L1].toString(),
                                .name =
                                    paint["name"_L1].toString().trimmed()};
                if (SeventvPaints::isValidPaintID(entry.id) &&
                    !entry.name.isEmpty())
                {
                    paints.push_back(std::move(entry));
                }
            }
            std::ranges::sort(paints, [](const auto &a, const auto &b) {
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            if (paints.empty())
            {
                failed();
                return;
            }
            this->fill();
        })
        .onError([failed](const NetworkResult &) {
            failed();
        })
        .execute();
}

void PaintPicker::fill()
{
    this->list_->clear();
    for (const auto &paint : allPaints())
    {
        auto *item = new QListWidgetItem(paint.name, this->list_);
        item->setData(ID_ROLE, paint.id);
        if (paint.id == this->selected_)
        {
            this->list_->setCurrentItem(item);
        }
    }
    if (auto *search = this->findChild<QLineEdit *>())
    {
        this->filter(search->text());
    }
    if (auto *item = this->list_->currentItem())
    {
        this->list_->scrollToItem(item, QAbstractItemView::PositionAtCenter);
    }
}

void PaintPicker::filter(const QString &text)
{
    if (allPaints().empty())
    {
        return;
    }
    const auto wanted = text.trimmed();
    QListWidgetItem *first = nullptr;
    for (int i = 0; i < this->list_->count(); i++)
    {
        auto *item = this->list_->item(i);
        const bool hidden = !item->text().contains(wanted, Qt::CaseInsensitive);
        item->setHidden(hidden);
        if (!hidden && first == nullptr)
        {
            first = item;
        }
    }
    // Enter takes what's highlighted
    auto *current = this->list_->currentItem();
    if (!wanted.isEmpty() && (current == nullptr || current->isHidden()))
    {
        this->list_->setCurrentItem(first);
    }
}

void PaintPicker::accept()
{
    const auto *item = this->list_->currentItem();
    if (item == nullptr || item->isHidden())
    {
        return;
    }
    if (const auto id = item->data(ID_ROLE).toString(); !id.isEmpty())
    {
        this->picked_(id);
        this->close();
    }
}

}  // namespace chatterino
