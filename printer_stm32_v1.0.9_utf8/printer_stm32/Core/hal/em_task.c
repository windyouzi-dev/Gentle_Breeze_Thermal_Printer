#include "em_task.h"
#include "em_button.h"
#include "em_motor.h"
#include "em_printer.h"
#include "em_adc.h"

bool printer_test = false;
bool is_long_click_start = false;

void key_click_handle()
{
    printf("Button 单击!\n");
    printer_test = true;
}

void key_long_click_handle()
{
	if(is_long_click_start == true)//防止重复触发
			return;
		is_long_click_start = true;
    printf("Button 长按!\n");
    device_state_t *pdevice = get_device_state();
    bool longpress_abnormal_need_warn = false;
    // 不缺纸且不在打印中才执行
    if (pdevice->paper_state == PAPER_STATUS_NORMAL)
    {
        if (pdevice->printer_state == PRINTER_STATUS_FINISH ||
            pdevice->printer_state == PRINTER_STATUS_INIT)
        {
            printf("开始走纸\n");
            motor_start();
        }
        else
        {
					longpress_abnormal_need_warn = true;//不缺纸但现在打印机状态不对
        }
    }
    else
			longpress_abnormal_need_warn = true;		//长按且缺纸，报警
    if (longpress_abnormal_need_warn)
    {
        run_beep(BEEP_WARN);	//空的
				run_led(LED_WARN);
    }
}

void key_long_click_free_handle()
{
		is_long_click_start = false;
    printf("停止走纸\n");
    motor_stop();
}


/**
 * @brief 处理上报相关事件
 *
 */
void run_report()
{
		if (get_state_timeout())//10s周期上报 （检查是否到点）
		{
			clean_state_timeout();//复位超时标志
			read_all_sensors();//电池 温度 纸张
			if (get_ble_connect())
			{
				printf("设备状态上报 : 上报时间到\n");
				ble_report();//串口2发送 设备 状态（电池 温度 纸张 打印机所处状态）
			}
		}
    if (read_paper_irq_need_report_status())//缺纸上报 （中断）
    {
			printf("设备状态上报 : 纸张 短缺\n");
			ble_report();
    }
}

/**
 * @brief 处理打印相关事件
 *
 */
void run_printer()
{
    device_state_t *pdevice = get_device_state();
		#if START_PRINTER_WHEN_FINISH_RAED //先接收后打印
        if (pdevice->read_ble_finish == true)//蓝牙接受到A6 A6 A6 A6 01时，接收完毕
        {
					if (pdevice->printer_state == PRINTER_STATUS_FINISH ||
							pdevice->printer_state == PRINTER_STATUS_INIT)//接收完毕且没在打印
					{						
						pdevice->printer_state = PRINTER_STATUS_START;
						ble_report();
						printf("设备状态上报：定长打印中...预计打印%d行\n",get_ble_rx_leftline());
						run_beep(BEEP_PRINTER_START);
						run_led(LED_PRINTER_START);
						pdevice->read_ble_finish = false;//蓝牙读取结束设置为假
					}
        }
    #else
			// 未打印缓存超过200行时，触发开始打印
			if (get_ble_rx_leftline()> 200)
			{
					if (pdevice->printer_state == PRINTER_STATUS_FINISH ||
							pdevice->printer_state == PRINTER_STATUS_INIT)
					{
							pdevice->printer_state = PRINTER_STATUS_START;
							ble_report();
				printf("设备状态上报：不限长度打印中...\n");
							run_beep(BEEP_PRINTER_START);
							run_led(LED_PRINTER_START);
					}
			}
		#endif
    // 开始打印
    if (pdevice->printer_state == PRINTER_STATUS_START)
    {
        // 正常打印
        start_printing_by_queuebuf();
        pdevice->printer_state = PRINTER_STATUS_FINISH;
        ble_report();
    }
}

void task_report(void *pvParameters)
{
		int count = 0;
		printf("task_report 初始化\n");
		for (;;) // 任务不会退出
    {
			run_report(); //10s正常上报 和 缺纸上报
        vTaskDelay(100);
				count ++;
				if(count >= 50){//5秒钟一次日志（理想情况，实测7-8s）
					count = 0;//循环次数
					printf("task_report 运行中...\n");
				}
    }
}

void task_button(void *pvParameters)
{
		int count = 0;
		printf("task_button 初始化\n");
    for (;;) // 任务不会退出
    {
        key_check_run(); // 需要周期调用按键处理函数
        vTaskDelay(20);
				count ++;
				if(count >= 250){
					count = 0;
					printf("task_button 运行中...\n");
				}
    }
}

void task_printer(void *pvParameters)
{
		int count = 0;
		init_ble();
		printf("task_printer 初始化...\n");
	for (;;) // 任务不退出
    {
				ble_status_data_clean();//清除蓝牙初始化和at设置中缓存接收到的信息
        run_printer();
        vTaskDelay(1);
        if(printer_test){
            printer_test = false;
            testSTB();
        }
				count ++;
				if(count >= 5000){
					count = 0;
					printf("task_printer 运行中\n");
				}
    }
}

void init_task()
{
    printf("init_task\n");
    init_device_state();		//电量，温度，纸张等 设备状态 初始化
    init_timer();						//10s定时器初始化（定义， 创造， 定时）
    init_sensors();					//关LED灯
		init_queue();						//队列的读/写，接收到的未打印的剩余行数 初始化 为0
		adc_init();							//adc初始化，但是不取值（预热）
		init_printer();					//关闭步进电机，打印头和升压信号	
    xTaskCreate(
        task_report,  // 任务函数 
        "TaskReport", // 任务名
        128,         // 任务栈  (字word = 4字节)
        NULL,         // 任务参数
        1,            // 任务优先级, with 3 (configMAX_PRIORITIES - 1) 是最高的，0是最低的.
        NULL          // 任务句柄
    );

    xTaskCreate(
        task_button,  // 任务函数
        "TaskButton", // 任务名
        128,         // 任务栈
        NULL,         // 任务参数
        0,            // 任务优先级, with 3 (configMAX_PRIORITIES - 1) 是最高的，0是最低的.
        NULL          // 任务句柄
    );

    xTaskCreate(
        task_printer,  // 任务函数
        "TaskPrinter", // 任务名
        256,          // 任务栈
        NULL,          // 任务参数
        2,             // 任务优先级, with 3 (configMAX_PRIORITIES - 1) 是最高的，0是最低的.
        NULL           // 任务句柄
    );
}


