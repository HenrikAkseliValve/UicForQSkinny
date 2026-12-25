#include <QtGui/QGuiApplication>
#include <QtCore/QTimer>
#include <QStringBuilder>
#include <qskinny/QskWindow.h>
#include <qskinny/QskBox.h>
#include "main.hpp"

/*
 * Root layout for the dialog.
*/
class RootLayout : public QskLinearBox {
	Q_OBJECT

	public:
	/*
	 * Reference to controls from the main.qskui.
	*/
	ProgressUI ui;

	/*
	* Timer for the "progression".
	*/
	QTimer *timer;

	/*
	 * Simple constructor since we do not need anything complex.
	*/
	RootLayout(){
		// Required to be called so that things are initialized.
		this->ui.setup(this);
		this->setPanel(true);

		this->ui.lbl_item->setAlignment(Qt::AlignmentFlag::AlignHCenter);

		// Setup the timer.
		this->timer = new QTimer(this);
		QObject::connect(timer, SIGNAL(timeout()), this, SLOT(on_progress()));

	}

	public Q_SLOTS:

	/*
	 * Reaction when `timer` timeout happens.
	*/
	void on_progress(){
		qreal value = this->ui.progress->value() + 1.0;
		this->ui.progress->setValue(value);

		QString valuestr = QString::number(value, 'f', 0).rightJustified(3) % QChar('%');

		this->ui.lbl_item->setText(valuestr);
		if (value == 100.0) on_cancel();
	}
	
	/*
	 * Callback on that calculation should start.
	*/
	void on_start(){
		this->ui.progress->setValue(0.0);
		this->ui.lbl_item->setText(QStringLiteral("  0%"));
		this->timer->start(250);
		this->ui.btn_cancel->setEnabled(true);
	}

	/*
	 * Callback on that calculation cancel it self.
	*/
	void on_cancel(){
		this->ui.btn_cancel->setEnabled(false);
		this->timer->stop();
	}

};

/*
 * Simple QSkinny start that allocates a `RootLayout`.
*/
int main(int argc, char** argv){

	QGuiApplication app(argc, argv);
	
	QskWindow mainwindow;
	mainwindow.resize(400, 300);
	mainwindow.setTitle("Progressing");

	RootLayout *uiroot = new RootLayout();
	mainwindow.addItem(uiroot);

	mainwindow.show();

	return app.exec();
}

#include "main.moc"