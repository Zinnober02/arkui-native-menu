import { router } from '@kit.ArkUI';
import { setPageSize, setVpPerPx, showXComponentMenu } from 'libentry.so';

@Entry
@Component
struct XComponentPage {
  aboutToAppear(): void {
    setVpPerPx(this.getUIContext().px2vp(1.0));
  }

  build() {
    Stack({ alignContent: Alignment.BottomStart }) {
      XComponent({ id: 'menu-surface', type: XComponentType.SURFACE, libraryname: 'entry' })
        .width('100%')
        .height('100%')

      Column()
        .width('100%')
        .height('100%')
        .onMouse((event: MouseEvent) => {
          if (event.button === MouseButton.Right && event.action === MouseAction.Press) {
            const rc: number = showXComponentMenu(event.windowX, event.windowY + 2);
            console.info('xcomponent context menu rc=' + rc);
          }
        })

      Column({ space: 10 }) {
        Text('XComponent surface + native menu')
          .fontSize(13)
          .fontColor(0xFFDDE6F5)
        Row({ space: 12 }) {
          Button('Show menu')
            .onClick(() => {
              const rc: number = showXComponentMenu(400, 260);
              console.info('xcomponent show menu rc=' + rc);
            })
          Button('Back')
            .onClick(() => {
              router.back();
            })
        }
      }
      .margin({ left: 40, bottom: 40 })
      .alignItems(HorizontalAlign.Start)
    }
    .width('100%')
    .height('100%')
    .onAreaChange((oldValue: Area, newValue: Area) => {
      const width: number = newValue.width as number;
      const height: number = newValue.height as number;
      if (width > 0 && height > 0) {
        setPageSize(width, height);
      }
    })
  }
}
