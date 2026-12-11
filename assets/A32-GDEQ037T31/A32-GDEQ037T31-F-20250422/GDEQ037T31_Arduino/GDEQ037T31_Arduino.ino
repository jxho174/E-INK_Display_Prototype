#include <SPI.h>
#include"Ap_29demo.h"
//IO settings
int BUSY_Pin = A14; 
int RES_Pin = A15; 
int DC_Pin = A16; 
int CS_Pin = A17; 


#define EPD_W21_CS_0 digitalWrite(CS_Pin,LOW)
#define EPD_W21_CS_1 digitalWrite(CS_Pin,HIGH)
#define EPD_W21_DC_0  digitalWrite(DC_Pin,LOW)
#define EPD_W21_DC_1  digitalWrite(DC_Pin,HIGH)
#define EPD_W21_RST_0 digitalWrite(RES_Pin,LOW)
#define EPD_W21_RST_1 digitalWrite(RES_Pin,HIGH)
#define isEPD_W21_BUSY digitalRead(BUSY_Pin)
////////FUNCTION//////
void SPI_Write(unsigned char value);
void EPD_W21_WriteDATA(unsigned char command);
void EPD_W21_WriteCMD(unsigned char command);
//EPD
//EPD
void EPD_W21_Init(void);
void EPD_init(void);
void PIC_display (const unsigned char* picData);
void EPD_sleep(void);
void EPD_refresh(void);
void lcd_chkstatus(void);
void PIC_display_Clear(void);
//Display canvas function
void EPD_Display(unsigned char *Image); 


//Fast
void EPD_init_Fast(void);
//Part
void PIC_display_Basemap(const unsigned char* picData);
void EPD_Dis_Part(unsigned int x_start,unsigned int y_start,const unsigned char * new_data,unsigned int PART_COLUMN,unsigned int PART_LINE,unsigned char mode); //mode 0: first  1: other...
void EPD_Part_Init(void);
void Power_off(void);
void EPD_init_Part(void);
void PIC_display(const unsigned char *new_data);
void setup() {
   pinMode(BUSY_Pin, INPUT); 
   pinMode(RES_Pin, OUTPUT);  
   pinMode(DC_Pin, OUTPUT);    
   pinMode(CS_Pin, OUTPUT);    
   //SPI
   SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0)); 
   SPI.begin ();
}
//Tips//
/*When the electronic paper is refreshed in full screen, the picture flicker is a normal phenomenon, and the main function is to clear the display afterimage in the previous picture.
  When the local refresh is performed, the screen does not flash.*/
/*When you need to transplant the driver, you only need to change the corresponding IO. The BUSY pin is the input mode and the others are the output mode. */


unsigned char oldData[12480];
void loop() {
  while(1)
  {
//Clean
		EPD_init(); //EPD init
	  PIC_display_Clear();//Clean
		EPD_sleep();	
		delay(1000); //1s	
		/************Fast picture display(1.5s)*******************/		
		EPD_init_Fast(); //EPD init
	  PIC_display(gImage_main_0);
		EPD_sleep();		
	  delay(1000); //1s	
		EPD_init_Fast(); //EPD init
	  PIC_display(gImage_main_1);		
    EPD_sleep();	
    delay(1000); //1s			
		
		EPD_init(); //EPD init
	  PIC_display_Clear();//Clean
		//Partial Refresh
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_0);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_1);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_2);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_3);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_4);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_5);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_6);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_7);
		EPD_init_Part(); //EPD init Part
		PIC_display(gImage_main_8);
    delay(1000); //1s	
		
		EPD_init(); //EPD init
	  PIC_display_Clear();//Clean
		EPD_sleep();	
		delay(1000); //1s	

  }


}

//////////////////////SPI///////////////////////////////////
void delay_xms(unsigned int xms)
{
   delay(xms);
}


void SPI_Write(unsigned char value)                                    
{                                                           
    SPI.transfer(value);

}

void EPD_W21_WriteCMD(unsigned char command)
{
  EPD_W21_CS_0;                   
  EPD_W21_DC_0;   // command write
  SPI_Write(command);
  EPD_W21_CS_1;
}
void EPD_W21_WriteDATA(unsigned char command)
{
  EPD_W21_CS_0;                   
  EPD_W21_DC_1;   // command write
  SPI_Write(command);
  EPD_W21_CS_1;
}


/////////////////EPD settings Functions/////////////////////

void EPD_W21_Init(void)
{
  delay_xms(100);//At least 10ms delay 	
	EPD_W21_RST_0;		// Module reset
	delay_xms(20);//At least 10ms delay 
	EPD_W21_RST_1;
	delay_xms(20);//At least 10ms delay 
	
}

//UC8253
void EPD_init(void)
{	
	EPD_W21_Init(); //Electronic paper IC reset  
	
  EPD_W21_WriteCMD(0x04);  //Power on
	lcd_chkstatus();        //waiting for the electronic paper IC to release the idle signal

	EPD_W21_WriteCMD(0X50);  //VCOM AND DATA INTERVAL SETTING			
	EPD_W21_WriteDATA(0x97); //WBmode:VBDF 17|D7 VBDW 97 VBDB 57		WBRmode:VBDF F7 VBDW 77 VBDB 37  VBDR B7	
	
}
void EPD_init_Fast(void) //1.5s
{	
	EPD_W21_Init(); //Electronic paper IC reset  

	
  EPD_W21_WriteCMD(0x04);  //Power on
	lcd_chkstatus();        //waiting for the electronic paper IC to release the idle signal

	EPD_W21_WriteCMD(0xE0);
	EPD_W21_WriteDATA(0x02); 

	EPD_W21_WriteCMD(0xE5);
	EPD_W21_WriteDATA(0x5A);  

}	

void EPD_init_Part(void)
{	
	EPD_W21_Init(); //Electronic paper IC reset  

	
  EPD_W21_WriteCMD(0x04);  //Power on
	lcd_chkstatus();        //waiting for the electronic paper IC to release the idle signal

	EPD_W21_WriteCMD(0xE0);
	EPD_W21_WriteDATA(0x02); 

	EPD_W21_WriteCMD(0xE5);
	EPD_W21_WriteDATA(0x6E);
		
	EPD_W21_WriteCMD(0x50); 
	EPD_W21_WriteDATA(0xD7);
	
}	
void EPD_sleep(void)
{
		EPD_W21_WriteCMD(0X02);  	//power off
	  lcd_chkstatus();          //waiting for the electronic paper IC to release the idle signal
		EPD_W21_WriteCMD(0X07);  	//deep sleep
		EPD_W21_WriteDATA(0xA5); 
	
}


void PIC_display(const unsigned char *new_data)
{
    unsigned int i;
	  //Write Data
		EPD_W21_WriteCMD(0x10);	       //Transfer old data
	  for(i=0;i<12480;i++)	  
    {	
			 EPD_W21_WriteDATA(oldData[i]);  //Transfer the actual displayed data
    }	
		EPD_W21_WriteCMD(0x13);		     //Transfer new data
	  for(i=0;i<12480;i++)	     
	  {
	    EPD_W21_WriteDATA(new_data[i]);  //Transfer the actual displayed data
       oldData[i]=new_data[i]; 
	  }
			
	 //Refresh
	  EPD_W21_WriteCMD(0x12);		//DISPLAY REFRESH 	
		delay_xms(1);	  //!!!The delay here is necessary, 200uS at least!!!     
		lcd_chkstatus();          //waiting for the electronic paper IC to release the idle signal
    
		 Power_off();
}


void PIC_display_Clear(void)
{
    unsigned int i;
	  //Write Data
		EPD_W21_WriteCMD(0x10);	       //Transfer old data
	  for(i=0;i<12480;i++)	  
    {	
	    EPD_W21_WriteDATA(oldData[i]); 
    }
		EPD_W21_WriteCMD(0x13);		     //Transfer new data
	  for(i=0;i<12480;i++)	     
	  {
	    EPD_W21_WriteDATA(0xFF);  //Transfer the actual displayed data
			oldData[i]=0xFF; 
	  }
		//Refresh
  	EPD_W21_WriteCMD(0x12);		//DISPLAY REFRESH 	
		delay_xms(1);	             //!!!The delay here is necessary, 200uS at least!!!     
		lcd_chkstatus();          //waiting for the electronic paper IC to release the idle signal

		 Power_off();
}

void lcd_chkstatus(void)
{
	while(!isEPD_W21_BUSY); //0:BUSY, 1:FREE
                     
}


void Power_off(void)
{	
	EPD_W21_WriteCMD(0x02); //POWER ON
	lcd_chkstatus();
}