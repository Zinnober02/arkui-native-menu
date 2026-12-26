import { NodeContent, router } from '@kit.ArkUI';
import {
  probe, registerTimingListener, runSelfDrawnDemo, runSelfTest, runStressTest, runTimingStep, selfTestSummary,
  setPageSize, setVpPerPx
} from 'libentry.so';

// 关闭动画时序测试的目标延迟（毫秒），A/B 两组测试的自变量
const TIMING_DELAYS: number[] = [0, 1, 5, 10, 20, 50];
// 与 timing_test.h 的 kTimingAction* 一致
const ACTION_BEGIN: number = 0;
const ACTION_DISMISS: number = 1;
const ACTION_RESULT: number = 2;
const ACTION_SNAPSHOT: number = 3;
const ACTION_CLEANUP: number = 4;
const ACTION_FINAL: number = 5;
const ACTION_WAIT: number = 6;
// 等待阶段推进的轮询间隔与上限：固定延时只作为上限，不做动画时长的猜测
const WAIT_POLL_MS: number = 16;
const WAIT_POLL_LIMIT: number = 32;
// 回归测试每一步之间的间隔
const SELFTEST_STEP_MS: number = 400;

@Entry
@Component
struct Index {
  private content: NodeContent = new NodeContent();
  private timingBusy: boolean = false;

  aboutToAppear(): void {
    setTimeout(() => {
      setVpPerPx(this.getUIContext().px2vp(1.0));
      const rc: number = runSelfDrawnDemo(this.content);
      console.info('self drawn demo rc=' + rc + ' ' + probe());
    }, 800);
    // 页面启动不跑任何测试，只有点击页面上的触发区才会开始
    const registered: number = registerTimingListener((mode: number) => {
      console.info('[timing] trigger mode=' + mode);
      if (mode === 2) {
        this.runRegression();
      } else {
        this.runTiming(mode);
      }
    });
    console.info('timing listener registered rc=' + registered);
  }

  private sleep(ms: number): Promise<void> {
    return new Promise<void>((resolve) => {
      setTimeout(() => {
        resolve();
      }, ms);
    });
  }

  private step(mode: number, action: number, delayMs: number): void {
    console.info('[timing:js] ' + runTimingStep(mode, action, delayMs));
  }

  // 等到这次显示或关闭真正完成，固定间隔只作为上限
  private async waitSettled(mode: number): Promise<void> {
    for (let poll = 0; poll < WAIT_POLL_LIMIT; poll++) {
      const line: string = runTimingStep(mode, ACTION_WAIT, poll);
      if (line.indexOf('settled=1') >= 0) {
        return;
      }
      await this.sleep(WAIT_POLL_MS);
    }
    console.warn('[timing] 等待超时 mode=' + mode);
  }

  // 6 个延迟依次跑一遍：Show -> Dismiss -> 延迟后重新 Show 或 Destroy
  private async runTiming(mode: number): Promise<void> {
    if (this.timingBusy) {
      console.warn('[timing] 上一轮还没结束，忽略 mode=' + mode);
      return;
    }
    this.timingBusy = true;
    console.info('[timing] sequence start mode=' + mode);
    for (const delayMs of TIMING_DELAYS) {
      this.step(mode, ACTION_BEGIN, delayMs);
      await this.waitSettled(mode);
      this.step(mode, ACTION_DISMISS, delayMs);
      await this.sleep(delayMs);
      this.step(mode, ACTION_RESULT, delayMs);
      await this.waitSettled(mode);
      this.step(mode, ACTION_SNAPSHOT, delayMs);
      this.step(mode, ACTION_CLEANUP, delayMs);
      await this.waitSettled(mode);
      this.step(mode, ACTION_FINAL, delayMs);
    }
    console.info('[timing] sequence done mode=' + mode);
    this.timingBusy = false;
  }

  // 第三个触发区：跑自测 10 步与 3 种压力模式
  private async runRegression(): Promise<void> {
    for (let step = 0; step < 10; step++) {
      console.info('[selftest:' + step + '] ' + runSelfTest(step));
      await this.sleep(SELFTEST_STEP_MS);
    }
    console.info('[selftest:summary] ' + selfTestSummary());
    for (let mode = 0; mode < 3; mode++) {
      console.info('[stress:' + mode + '] ' + runStressTest(mode));
      await this.sleep(SELFTEST_STEP_MS);
    }
  }

  build() {
    Stack({ alignContent: Alignment.TopStart }) {
      ContentSlot(this.content)
      Button('XComponent 菜单测试')
        .fontSize(12)
        .height(30)
        .position({ right: 12, top: 12 })
        .onClick(() => {
          router.pushUrl({ url: 'pages/XComponentPage' });
        })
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
