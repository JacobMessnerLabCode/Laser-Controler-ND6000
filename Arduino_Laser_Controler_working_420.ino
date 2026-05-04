/*
Written By Jacob Messner last edit: 05/04/2026
This code is used to control the nd6000 dye laser, 2 Inrad III autotrackers, and gentec E Maestro power meter.
All 4 must be plugged into their corresponding port on the controller or it will not run. 
the Maestro should have analouge enabled in the Serial Commands menu, and its range should be set to 3mJ

*/

#include <Modulino.h>
#include <Wire.h>

#include <Arduino_H7_Video.h>
#include <Arduino_GigaDisplayTouch.h>
#include <lvgl.h>
#include <Arduino_GigaDisplay.h>

#include <RPC.h>

Arduino_H7_Video Display(800, 480, GigaDisplayShield);
Arduino_GigaDisplayTouch Touch;
GigaDisplayRGB rgb;

ModulinoKnob knob1(0x3A); //right knob
ModulinoKnob knob2(0x3B); //left knob

lv_obj_t * ta_inputs[6];
lv_obj_t * ta_displays[6]; // The new "Post-Enter" display boxes
lv_obj_t * current_ta;

//global variable for knob position & sensitivity
int last_knob_position_1 = 0;
int last_knob_position_2 = 0;
int knob_sensitivity = 1;

//global variable for displacment. Displacment is not the current wavelength, it is meant to indicate the position of the sled
float sled_displacment = 0.000;
float correction = -10.295;

//HostSerial USBport;

//keypad layout matrix
static const char * btnm_map[] = {
    "1", "2", "3", "\n",
    "4", "5", "6", "\n",
    "7", "8", "9", "\n",
    "-", "0", ".", "\n",
    "Del", "Enter", ""
};

void setup() {
  //initalizes touch screen
  Display.begin();
  Touch.begin();

  //knob Initialization
  Serial.begin(115200);
  Modulino.begin();
  knob1.begin();
  knob2.begin();
  last_knob_position_1 = knob1.get();
  last_knob_position_2 = knob2.get();
  
  rgb.begin();
  rgb.on(100, 0, 100);
  
  //sets up the autotrackers communication
  Serial1.begin(9600, SERIAL_7E1); //RX/TX 1 right AUTO
  Serial1.setTimeout(50);
  Serial2.begin(9600, SERIAL_7E1); //RX/TX 0 left AUTO
  Serial2.setTimeout(50);

  //M4 begin
  RPC.begin();
  
  //sets up dye laser communication
  Serial3.begin(9600, SERIAL_8N2); //RX/TX 2, however, this port has had its 2 and 3 pins switched, for some reason the laser uses this pinout as opposed to the autotrackers
  Serial3.setTimeout(50);

  sled_displacment = 507+correction; //sets sled displacment to zero level. Technically the sled can move further by like 1nm, however I would advise against attempting this. it will fuck with your zero

  //enables USB port
  //USBport.begin();

  rgb.on(0, 100, 0);

  const char* labels[] = {"AutoTracker 1 Angle", "AutoTracker 2 Angle", "AutoTracker 1 MRate", "AutoTracker 2 MRate", "Wave Length", "Power"};

  for(int i = 0; i < 6; i++) {
    // 1. Create the Title Label
    lv_obj_t * label = lv_label_create(lv_scr_act());
    lv_label_set_text(label, labels[i]);
    // Align the label ABOVE the corresponding input box
    // x=0 (centered horizontally relative to the box), y=-35 (35 pixels above)
    lv_obj_align(label, LV_ALIGN_CENTER, 140, -170 + (i * 70) - 35);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0); // Clean, readable font

    // 2. Create Input Boxes (Left Column)
    if (i < 5){
    ta_inputs[i] = lv_textarea_create(lv_scr_act());
    lv_textarea_set_one_line(ta_inputs[i], true);
    lv_obj_set_size(ta_inputs[i], 160, 50);
    lv_obj_align(ta_inputs[i], LV_ALIGN_CENTER, 140, -170 + (i * 70));
    lv_obj_add_event_cb(ta_inputs[i], ta_event_handler, LV_EVENT_CLICKED, NULL);
    }
    // 3. Create Display Boxes (Right Column - for "Confirmed" values)
    ta_displays[i] = lv_textarea_create(lv_scr_act());
    lv_textarea_set_one_line(ta_displays[i], true);
    lv_obj_set_size(ta_displays[i], 120, 50);
    lv_obj_align(ta_displays[i], LV_ALIGN_CENTER, 300, -170 + (i * 70));
    lv_obj_add_state(ta_displays[i], LV_STATE_DISABLED); 
    if (i == 0){
      lv_textarea_set_text(ta_displays[i], String(get_angle(Serial1), 3).c_str());
    }
    else if (i == 1) {
      lv_textarea_set_text(ta_displays[i], String(get_angle(Serial2), 3).c_str());
    }
    else if (i == 4) {
      lv_textarea_set_text(ta_displays[i], String(sled_displacment, 3).c_str());
    }
    else if (i == 5){
      lv_textarea_set_text(ta_displays[i], String(RPC.call("averaged_reading", 100).as<float>(), 2).c_str());
    }
    
    else {
      lv_textarea_set_text(ta_displays[i], "0.000");
    }

    lv_obj_set_style_bg_color(ta_displays[i], lv_palette_main(LV_PALETTE_GREY), 0);
  }

  current_ta = ta_inputs[0];
  lv_obj_add_state(current_ta, LV_STATE_FOCUSED);

  lv_obj_t * btnm = lv_btnmatrix_create(lv_scr_act());
  lv_btnmatrix_set_map(btnm, btnm_map);
  lv_obj_set_size(btnm, 320, 340); // Width reduced to 320, Height to 340 
  lv_obj_align(btnm, LV_ALIGN_CENTER, -130, -40); // Shifted up slightly to make room 

  lv_btnmatrix_set_btn_width(btnm, 12, 1); // Del [cite: 28]
  lv_btnmatrix_set_btn_width(btnm, 13, 2); // Enter [cite: 28]
  lv_obj_add_event_cb(btnm, keypad_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

  // --- Red Shift Button (Higher) ---
  lv_obj_t * btn_red = lv_btn_create(lv_scr_act());
  lv_obj_set_size(btn_red, 150, 50); 
  // Positioned at Y=165 (just below the smaller keypad)
  lv_obj_align(btn_red, LV_ALIGN_CENTER, -215, 165); 
  lv_obj_set_style_bg_color(btn_red, lv_palette_main(LV_PALETTE_RED), 0);
  lv_obj_add_event_cb(btn_red, shift_event_handler, LV_EVENT_CLICKED, NULL);

  lv_obj_t * label_red = lv_label_create(btn_red);
  lv_label_set_text(label_red, "Red Shift");
  lv_obj_center(label_red);

  // --- Blue Shift Button (Higher) ---
  lv_obj_t * btn_blue = lv_btn_create(lv_scr_act());
  lv_obj_set_size(btn_blue, 150, 50);
  lv_obj_align(btn_blue, LV_ALIGN_CENTER, -45, 165);
  lv_obj_set_style_bg_color(btn_blue, lv_palette_main(LV_PALETTE_BLUE), 0);
  lv_obj_add_event_cb(btn_blue, shift_event_handler, LV_EVENT_CLICKED, NULL);

  lv_obj_t * label_blue = lv_label_create(btn_blue);
  lv_label_set_text(label_blue, "Blue Shift");
  lv_obj_center(label_blue);

  // --- Replace Power Input with Optimize Button ---
  lv_obj_t * btn_opt = lv_btn_create(lv_scr_act());
  lv_obj_set_size(btn_opt, 140, 40);
  lv_obj_align(btn_opt, LV_ALIGN_CENTER, 140, 180); // Align where ta_inputs[5] was
  lv_obj_add_event_cb(btn_opt, optimize_event_handler, LV_EVENT_CLICKED, NULL);

  lv_obj_t * label_opt = lv_label_create(btn_opt);
  lv_label_set_text(label_opt, "Auto-Tune");
  lv_obj_center(label_opt);

  zero_reset_sled();
}

void loop() { //loops through these commands all the time. 
  lv_timer_handler();
  
  knob_event_handeler(knob1, 0, 2, last_knob_position_1, Serial1);
  last_knob_position_1 = knob1.get();
  
  knob_event_handeler(knob2, 1, 3, last_knob_position_2, Serial2);
  last_knob_position_2 = knob2.get();
  
  lv_textarea_set_text(ta_displays[5], String(RPC.call("averaged_reading", 100).as<float>(), 2).c_str());
  //Serial.println("CVU");
}

void ta_event_handler(lv_event_t * e) { //updates stuff
  lv_obj_t * target = (lv_obj_t *)lv_event_get_target(e);
  if(current_ta != NULL) lv_obj_clear_state(current_ta, LV_STATE_FOCUSED);
  current_ta = target;
  lv_obj_add_state(current_ta, LV_STATE_FOCUSED);
}

void keypad_event_handler(lv_event_t * e) { //handles keypads events
  lv_obj_t * obj = (lv_obj_t *)lv_event_get_target(e);
  uint32_t id = lv_btnmatrix_get_selected_btn(obj);
  if(id == LV_BTNMATRIX_BTN_NONE) return;
  const char * txt = lv_btnmatrix_get_btn_text(obj, id);
  int position = knob2.get();
  const char * knobstr = String(position).c_str();

  if (strcmp(txt, "Enter") == 0) {
    for(int i = 0; i < 6; i++) {
        if(current_ta == ta_inputs[i]) {
            
            float val = atof(lv_textarea_get_text(ta_inputs[i]));
            if (i < 4){
              val = constrain(val, -13, 13); //constrains it the max and min of the Inrad Auto Tracker IIIs
            }
            if (i == 4){
              val = constrain(val, 507+correction, 980+correction); //constrains it the max and min of the Dye Laser aproxamately
            }
            
            char buffer[32];

            // This ensures "5" becomes "5.000" on the right side
            snprintf(buffer, sizeof(buffer), "%.3f", val);
            
            lv_textarea_set_text(ta_displays[i], buffer);
            
            if (i == 0) {
              RPC.call("reset_max");
              go_to_angle(val, Serial1, 0);
              delay(1500);
              Serial.println(RPC.call("get_max").as<float>(), 5);
            }
            else if (i == 1) {
              go_to_angle(val, Serial2, 0);
            }
            else if (i == 4 && val-sled_displacment != 0) {
              displace_wavelength(val-sled_displacment);
            }

            break;
        }
    }
  }
  
  else if (strcmp(txt, "Del") == 0) {
      lv_textarea_delete_char(current_ta);
  } 
  
  else if (strcmp(txt, ".") == 0) {
      // Basic Logic: Only add a decimal if one doesn't already exist
      const char * current_text = lv_textarea_get_text(current_ta);
      if (strchr(current_text, '.') == NULL) {
          lv_textarea_add_text(current_ta, ".");
      }
  }
  
  else {
      lv_textarea_add_text(current_ta, txt);
  }

}

void knob_event_handeler(ModulinoKnob &knob, int buttonIndex, int mRateIndex, int &last_knob_position, Stream &autoSerial) { // handles knob movment events

  int current_position = knob.get(); 

  while (current_position != last_knob_position) {

    int delta = current_position - last_knob_position;

    const char * current_mRateText = lv_textarea_get_text(ta_displays[mRateIndex]);
    float mRate = atof(current_mRateText);
    
    float change = delta * mRate*.001; // Example: change by 0.001 per click

    // 1. Get current value as a float
    const char * current_text = lv_textarea_get_text(ta_displays[buttonIndex]);
    float current_val = atof(current_text);
    float new_val = current_val + change;
    new_val = constrain(new_val, -13, 13); //constrains it the max and min of the Inrad Auto Tracker IIIs

    // 2. Create a buffer to hold the formatted string
    char buffer[32]; 

    // 3. Force 3 decimal places using %.3f
    snprintf(buffer, sizeof(buffer), "%.3f", new_val);

    // 4. Update the UI
    lv_textarea_set_text(ta_displays[buttonIndex], buffer);
    //Serial.print(new_val, 3)
    go_to_angle(new_val, autoSerial, 0);
    
    last_knob_position = current_position;
    current_position = knob.get();
  }
}

void shift_event_handler(lv_event_t * e) {
  lv_obj_t * btn = (lv_obj_t *)lv_event_get_target(e);
  lv_obj_t * label = lv_obj_get_child(btn, 0);
  const char * txt = lv_label_get_text(label);

  if(strcmp(txt, "Red Shift") == 0) {
      // Example: Shift positive 1.0 units
      displace_wavelength(.001); 
  }
  else if(strcmp(txt, "Blue Shift") == 0) {
    // Example: Shift negative 1.0 units
    displace_wavelength(-.001);
  }
}

void optimize_event_handler(lv_event_t * e) {
    
    int time = millis();
    rgb.on(150, 150, 0); // Purple
    char buffer1[32]; 
    char buffer2[32];
    float Powerthreshold = 1.5; //max acceptable power, higly dependent on dye and dye laser power, shift as needed, if too high it will go forever currently 590/610 dye laser output ~450W
    
    float firstAutoDelta = .05;    // the maximum range above and below the current autotracker postions that they will search.
    float secondAutoDelta = .05; //mabye dependent on dye?

    float initialPow = RPC.call("averaged_reading", 100).as<float>();

    float auto1pos = atof(lv_textarea_get_text(ta_displays[0]));
    float auto2pos = atof(lv_textarea_get_text(ta_displays[1]));

    while (RPC.call("averaged_reading", 100).as<float>() < Powerthreshold){
      //float auto1pos = atof(lv_textarea_get_text(ta_displays[0]));
      //float auto2pos = atof(lv_textarea_get_text(ta_displays[1]));
      
      // Optimize Tracker 1
      auto1pos =  direct_conversion(Serial1, auto1pos-firstAutoDelta, auto1pos+firstAutoDelta, Powerthreshold); //threshold should be .3 this is sorta the detection limit of the maestro
      //Update the UI
      snprintf(buffer1, sizeof(buffer1), "%.3f", auto1pos); 
      lv_textarea_set_text(ta_displays[0], buffer1);
      //check if good enough
      //delay(500);
      if (RPC.call("averaged_reading", 100).as<float>() > Powerthreshold) break;
      //optimize tracker 2
      auto2pos = direct_conversion(Serial2, auto2pos-secondAutoDelta, auto2pos+secondAutoDelta, Powerthreshold);//keep error threshold at abt 10% it works well :)
      //Update the UI
      snprintf(buffer2, sizeof(buffer2), "%.3f", auto2pos); 
      lv_textarea_set_text(ta_displays[1], buffer2); 
      //check if good enough
      //delay(500);
      if (RPC.call("averaged_reading", 100).as<float>() > Powerthreshold) break;
    }
  
  Serial.println(millis()-time);
  rgb.on(0, 100, 0);
}

float get_angle(Stream &autoSerial) { //grabs an angle from the autotracker plugged into the accociated serial port
  
  bool readingStatus = false;
  String str = "";

  while (readingStatus == false) { //loop to ensure that the angle recived is a valid, accurate measurment.
    
    readingStatus = false;
  
    while (autoSerial.available() == 0) {

      autoSerial.println("?POS");

      delay(5); //good amount of delay to reduce retrys on getting the angle
    }
    
    str = autoSerial.readStringUntil('\n'); 
    str.trim();

    readingStatus = isValidAngleReading(str);
    
    if (readingStatus) {
      
      return str.toFloat();
    }

  }
}

bool isValidAngleReading(String str) { //confirms that the angle measurment is an acceptable value, i.e. not a misread via serial
  
  if (str.length() != 7) return false;

  if (str[0] != '+' && str[0] != '-') return false;

  if (str[3] != '.') return false;

  for (int i = 1; i < 7; i++) {
    if (i == 3) continue;
    
    if (!isdigit(str[i])) return false;
  }
  return true;
}

void go_to_angle(float targetAngle, Stream &autoSerial, int colorIndicator) { //Sends an autotracker to a specified angle
  
  float startingAngle = get_angle(autoSerial);
  float currentAngle = startingAngle;
  
  targetAngle = round(targetAngle * 1000) / 1000.0; //gets rid of floating point errors

  //construct the command string. Should be format "GGO+-xxxxx" for +-xx.xxx
  char buf[16];
  snprintf(buf, sizeof(buf), "GGO%+06ld", (long)round(targetAngle * 1000));
  String command = String(buf); 
  command.trim();
  
  //turn on light while this is running to indicate that the motors are moving
  rgb.on(150, 100, 0);
  
  while (currentAngle != targetAngle){ //loops until the autotracker is at the target angle
    
    while (autoSerial.available() == 0){
      
      autoSerial.println(command);
      // it seems as though there should be a delay here, dont put one, it totally bricks it, dont know why
    }
    
    autoSerial.readStringUntil('\n'); //clears the serial que, just leave this here

    delay(10); //Wait until the autotracker should have moved to correct positon. This may make some movements from very low angles to very high angles take forever.
    currentAngle = get_angle(autoSerial);  //It is what it is, there is not any way to see where the autotracker is trying to go whilst its moving, so if there is an error we need to wait.
  }
  if (colorIndicator == 0) {
    rgb.on(0, 100, 0);
  }
  else{
    rgb.on(100, 0, 100);
  }
}

void displace_wavelength(float displacment) {

  if (displacment < 0) { //turns light red or blue durring redshift/blue shift
    rgb.on(0, 0, 150);
  }
  else {
    rgb.on(150, 0, 0);
  }
  //calculates value to send to command there is a wierd consant to divide by, idk dont ask me what it is
  sled_displacment = sled_displacment+displacment;
  
  float command_displacment = displacment / 0.0000334;
  long int_displacment = round(command_displacment); 
  
  //assembles command string(s)
  String tempFullVal = String(labs(int_displacment)); 
  while (tempFullVal.length() < 8) {
    tempFullVal = "0" + tempFullVal;
  }
  String sevenDigits = tempFullVal.substring(0, 8);
  String commandString = "8D";
  if (int_displacment < 0) {
    commandString += "-";
  }
  commandString += sevenDigits + "\r";

  //sends command string to laser serial port
  Serial3.print("8MN\r"); //prelude to printing out displacment, I dont know what these first two do
  delay(50);
  Serial3.print("8A20\r");
  delay(50);
  if (displacment <= 1) { //sets voltage of movment, higher voltage = faster movement, but less precice. I use 1.2 for short movment, and 2.4 for long movement
    Serial3.print("8V1.2\r"); 
  }
  else {
    Serial3.print("8V2.4\r"); 
  }
  delay(50);
  Serial3.print(commandString); //"8D-99999990\r" should zero reset
  delay(50);
  Serial3.print("8G\r"); //ends command I guess?
  

  delay(500*displacment); //waits for movment
  //turns led back to green
  rgb.on(0, 100, 0);
}

void zero_reset_sled() { //resets sled position to lowest posible point
  
  rgb.on(150, 0, 0);
  Serial3.print("8MN\r");
  delay(50);
  Serial3.print("8A20\r");
  delay(50);
  Serial3.print("8V2.4\r"); 
  delay(50);
  Serial3.print("8D-99999990\r"); 
  delay(50);
  Serial3.print("8G\r"); 

  //delay(240*1000); //waits max time to go to zero. comment out if reprograming device may be able to add a coin cell to save a value, and reduce this startup time. I sorta dont care enough to do that.
  rgb.on(0, 100, 0);
}

#define EPSILON 0.01

float direct_conversion(Stream &autoSerial, float lim_a, float lim_b, float EThreshold) {
    float mid;
    float peak_first_half, peak_second_half;

    // 1. Ensure lim_a is the lower bound [cite: 142, 143]
    if (lim_a > lim_b) {
        float temp = lim_a;
        lim_a = lim_b;
        lim_b = temp;
    }

    do {
        mid = (lim_a + lim_b) / 2.0f;

        // --- SCAN FIRST HALF (lim_a to mid) ---
        go_to_angle(lim_a, autoSerial, 1); // Move to start of range [cite: 147]
        delay(1500); 
        RPC.call("reset_max");             // Clear M4 buffer [cite: 276]
        if (RPC.call("averaged_reading", 50).as<float>() > EThreshold) return lim_a;
        

        go_to_angle(mid, autoSerial, 1);   // Scan to the midpoint
        delay(1500);
        peak_first_half = RPC.call("get_max").as<float>();
        if (RPC.call("averaged_reading", 50).as<float>() > EThreshold) return mid;
        

        // --- SCAN SECOND HALF (mid to lim_b) ---
        RPC.call("reset_max");             // Clear M4 buffer [cite: 278]
        go_to_angle(lim_b, autoSerial, 1); // Scan to the end
        delay(1500);
        peak_second_half = RPC.call("get_max").as<float>();
        if (RPC.call("averaged_reading", 50).as<float>() > EThreshold) return lim_b;

        // --- DECISION ---
        // We compare the peaks captured during the two distinct movements
        if (peak_first_half > peak_second_half) {
            // The max was in the first half, so the new range is [lim_a, mid]
            lim_b = mid; 
        } else {
            // The max was in the second half, so the new range is [mid, lim_b]
            lim_a = mid;
        }

    } while (abs(lim_b - lim_a) > EPSILON); // Continue until range is narrow enough 

    // Move to the final optimized position
    float final_pos = (lim_a + lim_b) / 2.0f;
    //go_to_angle(final_pos, autoSerial, 1);
    
    return final_pos;
}