#include "em_button.h"
#include "em_task.h"

//短按时间为 < 1s
#define SHORT_PRESS_TIME 1000

bool keyIsPress = false;
unsigned long clicktime = 0;	//记录按键按下的系统毫秒数
bool longPressIsStart = false;

void key_check_run(){
  if(keyIsPress == false){	//没按下，判断按键状态
    if( HAL_GPIO_ReadPin(BTN_GPIO_Port,BTN_Pin) == 0)
		{
      vTaskDelay(10);
      if( HAL_GPIO_ReadPin(BTN_GPIO_Port,BTN_Pin) == 0)
			{
        keyIsPress = true;
        clicktime = HAL_GetTick();//记录按下时刻
      }
    }
  }
  if(keyIsPress == true){		//按下了。
    if( HAL_GPIO_ReadPin(BTN_GPIO_Port,BTN_Pin) == 1)//现在按键没有被按下
		{
      if(HAL_GetTick() - clicktime > SHORT_PRESS_TIME)//松开按键后发现上一个是长按
			{
        printf("按键被长按——现在松开");
        key_long_click_free_handle();//不是长按开始 标志复位，步进电机停止（电机控制电平全为0,并且停止电机定时器防止过2ms继续输出电机控制电平）
        longPressIsStart = false;//清除长按标志
      }
			else
			{
        key_click_handle();//按键单击。打印测试 =true
      }
      keyIsPress = false;//恢复初始
    }
		else//现在按键被按下
		{
      if(HAL_GetTick() - clicktime > SHORT_PRESS_TIME)
			{
        if(longPressIsStart == false)//还不是长按
				{
          key_long_click_handle();//长按按键开始——事件
          longPressIsStart = true;//更新长按标志
        }
      }
    }
  }
}

