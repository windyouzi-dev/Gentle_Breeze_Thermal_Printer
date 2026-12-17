#include "em_printer.h"
#include "em_timer.h"

static uint32_t addTime[6] = {0};//六个加热通道的补偿时间，单位：微秒
//分别保存 STB1～STB6 六个加热通道需要增加的加热时间

// 每打印这些行，主动更新一次打印头温度。
#define TEMPERATURE_CHECK_INTERVAL 20U
// 黑点补偿系数。打印过深可调小基础时间，过浅可适当增大此系数。
#define HEAT_COMPENSATION_FACTOR 1U

//六个通道各自的固定补偿时间（某一通道浅色就补偿加热时间）
#define STB1_ADDTIME 0
#define STB2_ADDTIME 0
#define STB3_ADDTIME 0
#define STB4_ADDTIME 0
#define STB5_ADDTIME 0
#define STB6_ADDTIME 0

// 全局打印浓度 （heat_density %）
uint8_t heat_density = 64;


/**
 * @brief 失能所有通道(设置 选通 空闲)
 *
 */
static void set_stb_idle()
{
	HAL_GPIO_WritePin(STB1_GPIO_Port,STB1_Pin,GPIO_PIN_RESET);
  HAL_GPIO_WritePin(STB2_GPIO_Port,STB2_Pin,GPIO_PIN_RESET);
	HAL_GPIO_WritePin(STB3_GPIO_Port,STB3_Pin,GPIO_PIN_RESET);
	HAL_GPIO_WritePin(STB4_GPIO_Port,STB4_Pin,GPIO_PIN_RESET);
	HAL_GPIO_WritePin(STB5_GPIO_Port,STB5_Pin,GPIO_PIN_RESET);
	HAL_GPIO_WritePin(STB6_GPIO_Port,STB6_Pin,GPIO_PIN_RESET);
}

/**
 * @brief 打印前初始化 (升压+锁存信号初始化+通道失能+超时定时器开启)
 *
 */
static bool init_printing(void)
{
		printf("打印初始化:准备开启升压\n");
		// POWER ON
		HAL_GPIO_WritePin(VH_EN_GPIO_Port,VH_EN_Pin,GPIO_PIN_SET);
		printf("打印初始化:升压已开启\n");
		//锁存数据信号空闲
		HAL_GPIO_WritePin(LAT_GPIO_Port,LAT_Pin,GPIO_PIN_SET);
		//让所有通道空闲失能
    set_stb_idle();
		// 开启打印超时监听定时器（20s）
    if (!open_printer_timeout_timer())
    {
        HAL_GPIO_WritePin(VH_EN_GPIO_Port,VH_EN_Pin,GPIO_PIN_RESET);
        set_stb_idle();
        return false;
    }

    printf("打印初始化:超时定时器已启动\n");
    return true;
}

/**
 * @brief 打印后停止
 *
 */
static void stop_printing()
{
    
    // 关闭升压
		HAL_GPIO_WritePin(VH_EN_GPIO_Port,VH_EN_Pin,GPIO_PIN_RESET);\
		//锁存数据信号空闲
	  HAL_GPIO_WritePin(LAT_GPIO_Port,LAT_Pin,GPIO_PIN_SET);
		//让所有通道空闲失能
    set_stb_idle();
		// 关闭打印超时监听
    close_printer_timeout_timer();
}

/**
 * @brief 打印密度设置
 *
 * @param density
 */
void set_heat_density(uint8_t density)
{
    printf("打印密度设置 %d\n", density);
    heat_density = density;
}
/**
 * @brief 清除打印补偿时间
 *
 * @param 无
 */
static void clearAddTime(void)
{
    addTime[0] = addTime[1] = addTime[2] = addTime[3] = addTime[4] = addTime[5] = 0;
}

/**
 * @brief 统计一个字节中黑点（值为1的位）的数量
 *
 * @param value 点阵数据，取值范围0~255
 * @return uint8_t 黑点数量，取值范围0~8
 */
static uint8_t count_black_dots(uint8_t value)
{
    uint8_t count = 0;

    while (value != 0U)
    {
        value &= (uint8_t)(value - 1U);
        count++;
    }

    return count;
}

/**
 * @brief 发送一行数据
 *
 * @param data
 */
static void send_one_line_data(uint8_t *data)
{
    clearAddTime();//清除打印补偿时间
	
    // 每个通道负责8字节（64个点），补偿时间按实际黑点数量计算。
    for (uint8_t i = 0; i < 6; ++i)
    {
        uint32_t black_dots = 0;

        for (uint8_t j = 0; j < 8; ++j)
        {
            black_dots += count_black_dots(data[i * 8 + j]);
        }

        // 0~64个黑点对应0~4096微秒补偿，。
        addTime[i] = black_dots * black_dots * HEAT_COMPENSATION_FACTOR;
    }
		
		HAL_SPI_Transmit(&hspi1, data, TPH_DI_LEN, 0xFFFF);//SPI1句柄，发送地址起始地址，字节长度，超时时间
    
		//发送完数据后进行LAT锁存(高低高 低脉冲)
		HAL_GPIO_WritePin(LAT_GPIO_Port,LAT_Pin,GPIO_PIN_RESET);
		// 保持低电平 LAT_TIME 微秒
    hal_delay_us(LAT_TIME);
		HAL_GPIO_WritePin(LAT_GPIO_Port,LAT_Pin,GPIO_PIN_SET);
}

/**
 * @brief 单通道打印运行
 *
 * @param now_stb_num
 */
static void run_stb(uint8_t now_stb_num)
{
    switch (now_stb_num)
    {
    case 0:
				HAL_GPIO_WritePin(STB1_GPIO_Port,STB1_Pin,GPIO_PIN_SET);
				// （基础打印时间+补偿时间（随字节值）+通道补偿时间）× 打印浓度（%）
        us_delay( (PRINT_TIME + addTime[0] + STB1_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB1_GPIO_Port,STB1_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);//打印冷却时间
        break;
    case 1:
				HAL_GPIO_WritePin(STB2_GPIO_Port,STB2_Pin,GPIO_PIN_SET);
        us_delay((PRINT_TIME + addTime[1] + STB2_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB2_GPIO_Port,STB2_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);
        break;
    case 2:
				HAL_GPIO_WritePin(STB3_GPIO_Port,STB3_Pin,GPIO_PIN_SET);
        us_delay((PRINT_TIME + addTime[2] + STB3_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB3_GPIO_Port,STB3_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);
        break;
    case 3:
				HAL_GPIO_WritePin(STB4_GPIO_Port,STB4_Pin,GPIO_PIN_SET);
        us_delay((PRINT_TIME + addTime[3] + STB4_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB4_GPIO_Port,STB4_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);
        break;
    case 4:
				HAL_GPIO_WritePin(STB5_GPIO_Port,STB5_Pin,GPIO_PIN_SET);
        us_delay((PRINT_TIME + addTime[4] + STB5_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB5_GPIO_Port,STB5_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);
        break;
    case 5:
				HAL_GPIO_WritePin(STB6_GPIO_Port,STB6_Pin,GPIO_PIN_SET);
        us_delay((PRINT_TIME + addTime[5] + STB6_ADDTIME) * ((double)heat_density / 100));
				HAL_GPIO_WritePin(STB6_GPIO_Port,STB6_Pin,GPIO_PIN_RESET);
        us_delay(PRINT_END_TIME);
        break;
    default:
        break;
    }
}

/**
 * @brief 移动电机&开始打印
 *
 * @param need_stop 
 * @param stbnum
 */
bool move_and_start_std(bool need_stop, uint8_t stbnum)
{
    if (need_stop == true)
    {
				printf("打印停止\n");
				motor_stop();//AB通道全是低电平，驱动芯片给步进电机发送待机指令
				stop_printing();//关闭升压，锁存信号高点平复位，通道全关，关闭打印超时定时器
        return true;
    }
    // 4step一行
		//运行一拍
    motor_run();
		
    if (stbnum == ALL_STB_NUM)
    {
        // 所有通道打印
        for (uint8_t index = 0; index < 6; index++)
        {
            run_stb(index);//一个通道打印
            // 把电机运行信号插入通道加热中，减少打印卡顿和耗时
            if (index == 1 || index == 3 || index == 5)
            {
                motor_run();
            }
        }
				// motor_run_step(3);
    }
    else
    {
        // 单通道打印
        run_stb(stbnum);
        motor_run_step(3);//三拍
    }
    return false;
}

/**
 * @brief 打印错误（超时）检查
 * 
 * @param need_report 是否需BLE上报

 * @return true 打印出错
 * @return false 打印正常
 */
static print_result_e printing_error_check(void)
{
    if (get_printer_timeout_status())
    {
				printf("打印超时\n");
        return PRINT_RESULT_TIMEOUT;
    }
    if (get_device_state()->paper_state == PAPER_STATUS_LACK)
    {
        printf("缺纸\n");
        run_beep(BEEP_WARN);
				run_led(LED_WARN);//闪两次
        return PRINT_RESULT_NO_PAPER;
    }
    if (get_device_state()->temperature > 65)
    {
        printf("温度异常\n");
        run_beep(BEEP_WARN);
				run_led(LED_WARN);
        return PRINT_RESULT_OVERHEAT;
    }
    return PRINT_RESULT_OK;
}


///**
// * @brief 数组打印
// *
// * @param data
// * @param length 数据长度必须是整行 48*n
// */
//void start_printing(uint8_t *data, uint32_t len)
//{
//    uint32_t offset = 0;//已发送的字节数（/48是行数）
//    uint8_t *ptr = data;
//    bool need_stop = false;
//    if (!init_printing())//电压，锁存，通道，超时
//    {
//        return;
//    }
//    while (1)
//    {
//        if (len > offset)
//        {
//            // 发送一行数据 48byte*8=384bit
//            send_one_line_data(ptr);
//						
//            offset += TPH_DI_LEN; //字节数加48（1行）
//            ptr += TPH_DI_LEN;  //指针后移
//        }
//        else//已经发送完数据了向打印头
//            need_stop = true;
//        if (move_and_start_std(need_stop, ALL_STB_NUM))//停止，电机待机，降压，锁存初始，选通关，定时器关
//            break;
//        if(printing_error_check() != PRINT_RESULT_OK)//查看是否打印超时了
//            break;
//    }
//    motor_run_step(40);
//    motor_stop();
//    printf("打印完成\n");
//}

/**
 * @brief 可变队列打印
 *
 */
print_result_e start_printing_by_queuebuf(void)
{
    uint8_t *pdata = NULL;
		uint32_t printer_count = 0;										//已打印行数
    uint32_t received_count = get_blepack_count();//看蓝牙收了几行
    bool printing_stopped = false;
    print_result_e result = PRINT_RESULT_OK;
    if (!init_printing())//升压+锁存信号初始化+通道失能+超时定时器开启
    {
        return PRINT_RESULT_TIMER_ERROR;
    }
    while (1)
    {
        if (get_ble_rx_leftline() > 0)//还有剩余行数
        {
            pdata = read_to_printer();//读一行（新指针 = 读指针行地址），读指针+1
            if (pdata != NULL)
            {
								printer_count ++;
							send_one_line_data(pdata);//计算加热补偿时间，发送（spi句柄，起始地址，长度字节，超时时间），锁存低电平脉冲
                if (move_and_start_std(false, ALL_STB_NUM))//把一行 六个通道进行打印
                    break;

                if ((printer_count % TEMPERATURE_CHECK_INTERVAL) == 0U)
                {
                    read_temperature(); //
                }
            }
        }
        else
        {
                if (move_and_start_std(true, ALL_STB_NUM))//没有要打印的了，进行电机和打印机停止
                {
                    printing_stopped = true;
                    break;
                }
        }
        result = printing_error_check();//错误退出，（超时，缺纸，打印头过热）
        if(result != PRINT_RESULT_OK)
            break;
    }
    if (!printing_stopped)
    {
        motor_stop();
        stop_printing();
        clean_printbuffer();
    }

    if (result == PRINT_RESULT_OK)
    {
        motor_run_step(140);
    }

    motor_stop();
    printf("printer finish !!! 结果=%d 收到总行数=%lu 实际打印行数=%lu 丢弃行数=%lu\n",
                                    result,
                                    (unsigned long)received_count,
                                    (unsigned long)printer_count,
                                    (unsigned long)drop_line_cnt);  
    clean_blepack_count();
    drop_line_cnt = 0;
    return result;
}

/**
 * @brief 单通道数组打印
 *
 * @param stbnum
 * @param data
 * @param len
 */
void start_printing_by_onestb(uint8_t stbnum, uint8_t *data, uint32_t len)
{
    uint32_t offset = 0; //已送到打印头的字节数
    uint8_t *ptr = data; //下一行起始地址
    bool need_stop = false;
    if (!init_printing())
    {
        return;
    }
    while (1)
    {
        printf("printer 已打印的字节 %d\n", offset);
        if (len > offset)
        {
            // 发送一行数据 48byte*8=384bit
            send_one_line_data(ptr);
            offset += TPH_DI_LEN; //加一行字节数 48
            ptr += TPH_DI_LEN;
        }
        else
            need_stop = true;
        if (move_and_start_std(need_stop, stbnum))
            break;
        if(printing_error_check() != PRINT_RESULT_OK)
            break;
    }
		printf("printer end\n");
    motor_run_step(40);
    motor_stop();
		printf("printer end2\n");
}

static void setDebugData(uint8_t *print_data)//5行测试数据
{
    for (uint32_t cleardata = 0; cleardata < 48 * 5; ++cleardata)
    {
        print_data[cleardata] = 0x55;
    }
}
//每个通道各打印 5 行，共测试六个通道
void testSTB()
{
    uint8_t print_data[48 * 6];
    uint32_t print_len;
    printf("开始打印打印头选通引脚测试\n顺序: 1  2  3  4  5  6\n");
    print_len = 48 * 5;
    setDebugData(print_data);
    start_printing_by_onestb(0, print_data, print_len);
//    setDebugData(print_data);
    start_printing_by_onestb(1, print_data, print_len);
//    setDebugData(print_data);
    start_printing_by_onestb(2, print_data, print_len);
//    setDebugData(print_data);
    start_printing_by_onestb(3, print_data, print_len);
//    setDebugData(print_data);
    start_printing_by_onestb(4, print_data, print_len);
//    setDebugData(print_data);
    start_printing_by_onestb(5, print_data, print_len);
    printf("测试完成");
}

void init_printer()//仅一开始初始化使用
{
		init_motor();	//A B两H桥通道电平为0，为待机状态

    set_stb_idle();//全部 通道失能
	HAL_GPIO_WritePin(VH_EN_GPIO_Port,VH_EN_Pin,GPIO_PIN_RESET);//不要升压


}
