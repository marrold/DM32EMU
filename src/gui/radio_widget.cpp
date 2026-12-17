// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sarah Rose
#include "radio_widget.hpp"

#include <QFont>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QGuiApplication>
#include <QHideEvent>
#include <QPolygonF>
#include <QScreen>
#include <QWheelEvent>
#include <QSvgRenderer>
#include <QtMath>

namespace {

// The radio artwork (resources/baofeng_dm32-uv.svg) is drawn in a 380 x 880 view box.
// Everything below is in those coordinates. Only the part with the controls is shown:
// the antenna, the battery below the keypad and the empty margins either side are cropped, so the
// radio fills the widget and the screen is larger.
const QRectF VIEW(72, 78, 236, 674);
constexpr double CANVAS_W = 236.0;
constexpr double CANVAS_H = 674.0;

// The LCD fills the artwork's screen well (the lens bezel around it was removed from the SVG);
// the 240 x 320 frame keeps its 3:4 shape.
const QRectF SCREEN(117, 262.67, 146, 194.67);

QPointF toCanvas(const QPointF &p, double scale, const QPointF &origin)
{
	return (p - origin) / scale + VIEW.topLeft();
}

} // namespace

// A frameless window with the whole LCD drawn larger. It ignores the mouse, so it never
// takes the pointer away from the LCD that opened it.
class LcdPopup : public QWidget {
public:
	LcdPopup() : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
	{
		setAttribute(Qt::WA_ShowWithoutActivating);
		setAttribute(Qt::WA_TransparentForMouseEvents);
	}
	void setImage(const QImage &image, bool smooth)
	{
		image_ = image;
		smooth_ = smooth;
		scaled_ = QImage();
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), QColor("#020304"));
		const QRect inner = rect().adjusted(4, 4, -4, -4);
		if (!image_.isNull()) {
			const double dpr = devicePixelRatioF();
			const QSize target((int)std::lround(inner.width() * dpr), (int)std::lround(inner.height() * dpr));
			if (smooth_) {
				if (scaled_.size() != target) {
					scaled_ = image_.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
					scaled_.setDevicePixelRatio(dpr);
				}
				p.drawImage(inner.topLeft(), scaled_);
			} else {
				p.drawImage(inner, image_);
			}
		}
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor("#6b8d71"), 2));
		p.drawRect(rect().adjusted(1, 1, -1, -1));
	}

private:
	QImage image_, scaled_;
	bool smooth_ = true;
};

RadioWidget::RadioWidget(QWidget *parent) : QWidget(parent)
{
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	rebuild();
}

RadioWidget::~RadioWidget() = default;

QRectF RadioWidget::lcdWidgetRect() const
{
	const double scale = qMin(width() / CANVAS_W, height() / CANVAS_H);
	const QPointF origin((width() - CANVAS_W * scale) / 2.0, (height() - CANVAS_H * scale) / 2.0);
	return QRectF(origin + (SCREEN.topLeft() - VIEW.topLeft()) * scale, SCREEN.size() * scale);
}

// Show, move or hide the pop-out to match the pointer: it is up while the pointer is over the
// LCD. It goes to the right of the radio widget, or to the left when there is no room there,
// centred on the LCD and kept on the screen.
void RadioWidget::updatePopup()
{
	const bool want = zoom_on_hover_ && has_mouse_ && !frame_.isNull() && SCREEN.contains(mouse_canvas_) &&
			  isVisible();
	if (!want) {
		if (popup_) popup_->hide();
		return;
	}
	if (!popup_) popup_ = std::make_unique<LcdPopup>();
	popup_->setImage(frame_, smooth_);

	const QRectF lcd = lcdWidgetRect();
	const QPoint lcd_top_left = mapToGlobal(lcd.topLeft().toPoint());
	const QRect widget_global(mapToGlobal(QPoint(0, 0)), size());
	const QScreen *screen = QGuiApplication::screenAt(lcd_top_left + QPoint((int)lcd.width() / 2, (int)lcd.height() / 2));
	if (!screen) screen = QGuiApplication::primaryScreen();
	const QRect avail = screen->availableGeometry();

	QSize size_px((int)std::lround(lcd.width() * zoom_), (int)std::lround(lcd.height() * zoom_));
	const double fit = qMin(1.0, qMin((avail.height() - 20.0) / size_px.height(), (avail.width() - 20.0) / size_px.width()));
	size_px = QSize((int)std::lround(size_px.width() * fit), (int)std::lround(size_px.height() * fit));

	int x = widget_global.right() + 8;
	if (x + size_px.width() > avail.right()) x = widget_global.left() - 8 - size_px.width();
	x = qBound(avail.left(), x, avail.right() - size_px.width());
	int y = lcd_top_left.y() + (int)lcd.height() / 2 - size_px.height() / 2;
	y = qBound(avail.top(), y, avail.bottom() - size_px.height());

	popup_->setGeometry(QRect(QPoint(x, y), size_px));
	popup_->show();
	popup_->raise();
}

void RadioWidget::setZoomOnHover(bool on)
{
	zoom_on_hover_ = on;
	updatePopup();
}

// Hit areas over the artwork, by the names Machine::set_key() knows.
void RadioWidget::rebuild()
{
	buttons_.clear();
	auto add = [&](const QString &name, const QRectF &rect, double radius = 7) {
		buttons_.push_back({name, rect, radius});
	};

	// Below the screen: OK / menu; the D-pad (P1, P2, up, down); the home / back key.
	add("menu", QRectF(123, 487, 30, 68), 9);
	add("left", QRectF(157, 487, 20, 68), 7);
	add("right", QRectF(203, 487, 20, 68), 7);
	add("up", QRectF(177, 487, 26, 21), 5);
	add("down", QRectF(177, 534, 26, 21), 5);
	add("back", QRectF(227, 487, 30, 68), 9);	// one key, printed with home and back

	// The 3 x 4 keypad.
	static const char *const keys[4][3] = {{"1", "2", "3"}, {"4", "5", "6"}, {"7", "8", "9"}, {"*", "0", "#"}};
	const double kx[3] = {120, 167, 215};
	const double kw[3] = {45, 46, 45};
	for (int r = 0; r < 4; r++) {
		for (int c = 0; c < 3; c++) add(keys[r][c], QRectF(kx[c], 576 + 38 * r, kw[c], 26), c == 1 ? 2 : 12);
	}

	// Side keys on the left edge: PTT, then SK1 and SK2.
	add("ptt", QRectF(87, 320, 19, 140), 7);
	add("sk1", QRectF(88, 492, 18, 36), 7);
	add("sk2", QRectF(88, 544, 18, 36), 7);
}

QSize RadioWidget::sizeHint() const { return QSize(301, 860); }
QSize RadioWidget::minimumSizeHint() const { return QSize(201, 575); }

void RadioWidget::setFrame(const QImage &frame)
{
	frame_ = frame;
	scaled_dirty_ = true;
	update();
	if (popup_ && popup_->isVisible()) popup_->setImage(frame_, smooth_);
}

void RadioWidget::setSmoothing(bool on)
{
	smooth_ = on;
	scaled_dirty_ = true;
	update();
	if (popup_ && popup_->isVisible()) popup_->setImage(frame_, smooth_);
}

const RadioWidget::Button *RadioWidget::hitTest(const QPointF &canvas) const
{
	for (const auto &b : buttons_) {
		if (b.rect.contains(canvas)) return &b;
	}
	return nullptr;
}

void RadioWidget::releasePressed()
{
	if (!pressed_.isEmpty()) {
		emit keyChanged(pressed_, false);
		pressed_.clear();
	}
}

// The artwork is rendered once per widget size and device pixel ratio.
void RadioWidget::renderArtwork(const QSizeF &logical, double dpr)
{
	const QSize px((int)std::ceil(logical.width() * dpr), (int)std::ceil(logical.height() * dpr));
	if (!art_.isNull() && art_.size() == px) return;
	if (!svg_) svg_ = std::make_unique<QSvgRenderer>(QStringLiteral(":/baofeng_dm32-uv.svg"));
	art_ = QPixmap(px);
	art_.setDevicePixelRatio(dpr);
	art_.fill(Qt::transparent);
	QPainter ap(&art_);
	ap.setRenderHint(QPainter::Antialiasing, true);
	svg_->setViewBox(VIEW);
	svg_->render(&ap, QRectF(QPointF(0, 0), logical));
}

void RadioWidget::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.fillRect(rect(), palette().window());

	const double scale = qMin(width() / CANVAS_W, height() / CANVAS_H);
	const QPointF origin((width() - CANVAS_W * scale) / 2.0, (height() - CANVAS_H * scale) / 2.0);

	renderArtwork(QSizeF(CANVAS_W * scale, CANVAS_H * scale), devicePixelRatioF());
	p.drawPixmap(origin, art_);

	p.translate(origin);
	p.scale(scale, scale);
	p.translate(-VIEW.topLeft());

	// The LCD and a little glass glare over it.
	if (!frame_.isNull()) {
		if (smooth_) {
			// Scale once to the exact device pixel size of the LCD, then draw it 1:1.
			const double dpr = devicePixelRatioF();
			const QSize target((int)std::lround(SCREEN.width() * scale * dpr),
					   (int)std::lround(SCREEN.height() * scale * dpr));
			if (scaled_dirty_ || scaled_.size() != target) {
				scaled_ = frame_.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
				scaled_.setDevicePixelRatio(dpr);
				scaled_dirty_ = false;
			}
			p.save();
			p.resetTransform();
			p.drawImage(QPointF(origin.x() + (SCREEN.left() - VIEW.left()) * scale,
					    origin.y() + (SCREEN.top() - VIEW.top()) * scale), scaled_);
			p.restore();
		} else {
			p.setRenderHint(QPainter::SmoothPixmapTransform, false);
			p.drawImage(SCREEN, frame_);
		}
		QLinearGradient glare(SCREEN.topLeft(), SCREEN.bottomRight());
		glare.setColorAt(0.0, QColor(255, 255, 255, 26));
		glare.setColorAt(0.45, QColor(255, 255, 255, 6));
		glare.setColorAt(0.46, QColor(255, 255, 255, 0));
		p.setPen(Qt::NoPen);
		p.setBrush(glare);
		p.drawRect(SCREEN);
	} else {
		p.setPen(QColor("#59616d"));
		QFont f("DejaVu Sans");
		f.setPixelSize(9);
		p.setFont(f);
		p.drawText(SCREEN, Qt::AlignCenter | Qt::TextWordWrap, "Open a firmware image");
	}

	// Hover and pressed feedback over the artwork's own keys.
	for (const auto &b : buttons_) {
		const bool down = (b.name == pressed_);
		const bool hover = has_mouse_ && b.rect.contains(mouse_canvas_);
		if (!down && !hover) continue;
		p.setPen(Qt::NoPen);
		p.setBrush(down ? QColor(0, 0, 0, 120) : QColor(255, 255, 255, 40));
		p.drawRoundedRect(b.rect, b.radius, b.radius);
	}
}

QString RadioWidget::keyForEvent(QKeyEvent *event) const
{
	switch (event->key()) {
	case Qt::Key_Return:
	case Qt::Key_Enter:
	case Qt::Key_M: return "menu";
	case Qt::Key_Escape:
	case Qt::Key_Backspace:
	case Qt::Key_B: return "back";
	case Qt::Key_Left: return "left";
	case Qt::Key_Right: return "right";
	case Qt::Key_Up: return "up";
	case Qt::Key_Down: return "down";
	case Qt::Key_Asterisk: return "*";
	case Qt::Key_NumberSign: return "#";
	case Qt::Key_0: return "0";
	case Qt::Key_1: return "1";
	case Qt::Key_2: return "2";
	case Qt::Key_3: return "3";
	case Qt::Key_4: return "4";
	case Qt::Key_5: return "5";
	case Qt::Key_6: return "6";
	case Qt::Key_7: return "7";
	case Qt::Key_8: return "8";
	case Qt::Key_9: return "9";
	case Qt::Key_P: return "ptt";
	case Qt::Key_F1: return "sk1";
	case Qt::Key_F2: return "sk2";
	default: break;
	}
	if (event->text() == "#") return "#";
	if (event->text() == "*") return "*";
	return {};
}

void RadioWidget::keyPressEvent(QKeyEvent *event)
{
	if (event->isAutoRepeat()) {
		event->accept();
		return;
	}
	const QString name = keyForEvent(event);
	if (!name.isEmpty()) {
		if (name != pressed_) {
			releasePressed();
			pressed_ = name;
			emit keyChanged(name, true);
			update();
		}
		event->accept();
		return;
	}
	QWidget::keyPressEvent(event);
}

void RadioWidget::keyReleaseEvent(QKeyEvent *event)
{
	if (event->isAutoRepeat()) {
		event->accept();
		return;
	}
	const QString name = keyForEvent(event);
	if (!name.isEmpty() && name == pressed_) {
		releasePressed();
		update();
		event->accept();
		return;
	}
	QWidget::keyReleaseEvent(event);
}

void RadioWidget::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	const double scale = qMin(width() / CANVAS_W, height() / CANVAS_H);
	const QPointF origin((width() - CANVAS_W * scale) / 2.0, (height() - CANVAS_H * scale) / 2.0);
	const QPointF canvas = toCanvas(event->position(), scale, origin);
	if (const Button *b = hitTest(canvas)) {
		releasePressed();
		pressed_ = b->name;
		emit keyChanged(pressed_, true);
		update();
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void RadioWidget::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && !pressed_.isEmpty()) {
		releasePressed();
		update();
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void RadioWidget::mouseMoveEvent(QMouseEvent *event)
{
	const double scale = qMin(width() / CANVAS_W, height() / CANVAS_H);
	const QPointF origin((width() - CANVAS_W * scale) / 2.0, (height() - CANVAS_H * scale) / 2.0);
	mouse_canvas_ = toCanvas(event->position(), scale, origin);
	has_mouse_ = true;
	update();
	updatePopup();
	QWidget::mouseMoveEvent(event);
}

void RadioWidget::wheelEvent(QWheelEvent *event)
{
	if (zoom_on_hover_ && has_mouse_ && SCREEN.contains(mouse_canvas_)) {
		zoom_ = qBound(1.5, zoom_ + (event->angleDelta().y() > 0 ? 0.25 : -0.25), 4.0);
		updatePopup();
		event->accept();
		return;
	}
	QWidget::wheelEvent(event);
}

void RadioWidget::hideEvent(QHideEvent *event)
{
	if (popup_) popup_->hide();
	QWidget::hideEvent(event);
}

void RadioWidget::leaveEvent(QEvent *event)
{
	has_mouse_ = false;
	if (popup_) popup_->hide();
	releasePressed();
	update();
	QWidget::leaveEvent(event);
}
