# Opens a Qt Designer form (.ui) on its own, so its layout can be seen without the program around it.
import sys

from PySide6.QtCore import QFile
from PySide6.QtUiTools import QUiLoader
from PySide6.QtWidgets import QApplication

app = QApplication(sys.argv[:1])
source = QFile(sys.argv[1])
source.open(QFile.OpenModeFlag.ReadOnly)
form = QUiLoader().load(source)
if form is None:
    sys.exit('This form could not be loaded.')
form.show()
sys.exit(app.exec())
