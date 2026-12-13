# Maintainer: Saeed Badreldin <https://github.com/helwan-linux>
# المستودع: https://github.com/helwan-linux/hel-maze

pkgname=hel-maze
pkgver=2.0
pkgrel=1
pkgdesc="لعبة متاهة تعليمية رسمية لتوزيعة Helwan Linux مع نظام عرض تلقائي"
arch=('x86_64')
url="https://github.com/helwan-linux/hel-maze"
license=('MIT')
depends=('gtk3')
makedepends=('gcc' 'pkg-config')
source=("git+https://github.com/helwan-linux/hel-maze.git")
sha256sums=('SKIP')

build() {
  cd "$srcdir/hel-maze/maze"
  # بناء البرنامج مباشرة - الـ gcc سيتعرف على demo.h تلقائياً لوجوده في نفس المجلد
  gcc -O2 main.c -o hel-maze $(pkg-config --cflags --libs gtk+-3.0) -lm
}

package() {
  cd "$srcdir/hel-maze/maze"

  # 1. تثبيت الملف التنفيذي
  install -Dm755 hel-maze "$pkgdir/usr/bin/hel-maze"

  # 2. تثبيت الأيقونة
  install -Dm644 helwan-maze.png "$pkgdir/usr/share/icons/hicolor/48x48/apps/helwan-maze.png"

  # 3. تثبيت ملف الـ Desktop
  install -Dm644 helwan-maze.desktop "$pkgdir/usr/share/applications/helwan-maze.desktop"
}

post_install() {
  update-desktop-database -q
  gtk-update-icon-cache -q -t -f usr/share/icons/hicolor
}

post_upgrade() {
  post_install
}
