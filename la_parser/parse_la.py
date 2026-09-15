### Notes
# ACTs per ref stat needs to be modified to accomodate REFsb

import argparse
import sys
import re

VERBOSE = False

PIN_SWAP = True

OUTPUT_NAME = ""

### Time and cmd idxs
cmd_idx = -1
time_idx = -1

### vars for stats
cnt_refab = 0
cnt_rfmab = 0
cnt_refsb = 0
cnt_rfmsb = 0
acts = 0

cmd_dict = {
 #0b00000000000000: 'ACT'   , 
 0b00000000101001: 'WRP'   , 
 #0b0xxxxxxx101001: 'WRPA'  , 
 0b00000000000101: 'MRW'   , 
 0b00000000010101: 'MRR'   , 
 0b00000000001101: 'WR'    , 
 #0b0xxxxxxxx01101: 'WRA'   , 
 0b00000000011101: 'RD'    , 
 #0b0xxxxxxxx11101: 'RDA'   , 
 0b00000000000011: 'VrefCA', 
 #0b01xxxxxxx00011: 'VrefCS', 
 0b00000000010011: 'REFab' , 
 #0b0xx00xxxx10011: 'RFMab' , 
 #0b0xx11xxxx10011: 'REFsb' , 
 #0b0xx10xxxx10011: 'RFMsb' , 
 0b00000000001011: 'PREab' , 
 #0b0xx1xxxxx01011: 'PREsb' , 
 0b00000000011011: 'PREpb' , 
 0b00000000010111: 'SRE'   , 
 #0b0xx00xxxx10111: 'SREF'  , 
 #0b0xx1xxxxx10111: 'PDE'   , 
 0b00000000001111: 'MPC'   , 
 0b00000000011111: 'NOP'   , 
 #0b0xxxxxxxx11111: 'PDX'   , 
 0b00000000000001: 'RFU0'  , 
 0b00000000010001: 'RFU1'  , 
 0b00000000011001: 'RFU2'  , 
 0b00000000000111: 'RFU3'  , 
}

cmd_skip = {
 'SRE'   , 
 'SREF'  , 
 'PDE'   , 
 'NOP'   , 
 'PDX'   , 
 'RFU0'  , 
 'RFU1'  , 
 'RFU2'  , 
 'RFU3'  , 
}

CMD_MASK = 0b10000000011111
ACT_MASK = 0b10000000000011

def modRow (input: str):
    row_idx = input.find("row. ")
    col_idx = input.find("col. ")
    row_num = int(input[row_idx+5:col_idx])
    if row_num < 0:
        return input
    mod_row = row_num % 16
    #print (row_num , " -> " , mod_row)
    ret = input[:row_idx+5] + str(mod_row) + " " * (7 - len(str(mod_row))) + input[col_idx:]
    return ret

# Return timestamp in ns
def time2int(time: str)->int:
    time_tmp = time.split(" ")
    time_float = float(time_tmp[0]) * 1000 if time_tmp[1] == 'us' else float(time_tmp[0])
    return time_float

def get_cmd(data: int):
    if data >> 13 & 1 == 1: return ''
    cmd = cmd_dict.get(data & CMD_MASK, '')
    if cmd == '': 
        if data & ACT_MASK == 0:
            cmd = 'ACT'
        #cmd = cmd_dict.get(data & ACT_MASK, '')

    if cmd == 'VrefCA':
        if (data >> 12) & 1 == 1:
            cmd = 'VrefCS'
    if cmd == 'REFab':
        cmd = 'REF'
        if ((data >> 9) & 0b11) == 0b01:
            cmd = 'REFab'
        if ((data >> 9) & 0b11) == 0b00:
            cmd = 'RFMab'
        if ((data >> 9) & 0b11) == 0b11:
            cmd = 'REFsb'
        if ((data >> 9) & 0b11) == 0b10:
            cmd = 'RFMsb'
    if cmd == 'PREab':
        if (data >> 10) & 1 == 1:
            cmd = 'PREsb'
    if cmd == 'SRE':
        if (data >> 9) & 1 == 0:
            cmd = 'SREF'
    return cmd

def data_swp_pins(data):
    tmp = data
    data = 0
    data ^= ((tmp >> 9)  & 1)
    data ^= ((tmp >> 6)  & 1) << 1
    data ^= ((tmp >> 10) & 1) << 2
    data ^= ((tmp >> 5)  & 1) << 3
    data ^= ((tmp >> 11) & 1) << 4
    data ^= ((tmp >> 4)  & 1) << 5
    data ^= ((tmp >> 12) & 1) << 6
    data ^= ((tmp >> 3)  & 1) << 7
    data ^= ((tmp >> 13) & 1) << 8
    data ^= ((tmp >> 2)  & 1) << 9
    data ^= ((tmp >> 14) & 1) << 10
    data ^= ((tmp >> 1)  & 1) << 11
    data ^= ((tmp >> 15) & 1) << 12
    data ^= ((tmp >> 8)  & 1) << 13
    return data, tmp

def parse_line_raw(line: str):
    arr = line.split(",")
    if arr[cmd_idx] == "" or arr[cmd_idx] == "\n": return 'continue', -1
    data = int("0x" + arr[cmd_idx].strip('"'), 16) & 0x13FFF
    #pin shuffle
       
    time = arr[time_idx].replace("\n","")
    return time, data

def parse_line(line: str):
    arr = line.split(",")
    if arr[cmd_idx] == "" or arr[cmd_idx] == "\n": return 'continue', -1, -1
    if PIN_SWAP:
        data = int("0x" + arr[cmd_idx].strip('"'), 16) & 0xFFFF
    else:
        data = int("0x" + arr[cmd_idx].strip('"'), 16) & 0x13FFF
    tmp = data
    if PIN_SWAP:
        data, tmp = data_swp_pins(data)

    time = arr[time_idx].replace("\n","")
    return time, data, tmp

def parse_line_tz(line: str, last_clk: int):
    line.replace("\n","")
    arr = line.split(",")

    if arr[cmd_idx] == "" or arr[cmd_idx] == "\n": return 'continue', -1, last_clk, -1
    if PIN_SWAP:
        data = int("0x" + arr[cmd_idx].strip('"'), 16) & 0xFFFF
    else:
        data = int("0x" + arr[cmd_idx].strip('"'), 16) & 0x13FFF
    tmp = data
    if PIN_SWAP:
        data, tmp = data_swp_pins(data)

    time = arr[time_idx].replace("\n","")
    cur_clk = (data >> 16) & 1
    if last_clk == 0 and cur_clk == 1:
        return time, data & 0x3FFF, cur_clk, tmp
    else:
        return 'continue', data & 0x3FFF, cur_clk, tmp

def get_bk(input: int)->int:
    ret = 0
    ret ^= ((input >> 7) & 1) <<1
    ret ^= ((input >> 6) & 1)
    return ret

def get_bg(input: int)->int:
    ret = 0
    ret ^= ((input >> 10) & 1) <<2
    ret ^= ((input >> 9) & 1) <<1
    ret ^= ((input >> 8) & 1)
    return ret

def get_cid(input: int)->int:
    ret = 0
    ret ^= ((input >> 12) & 1) <<1
    ret ^= ((input >> 11) & 1)
    return ret

def get_row1(input: int)->int:
    ret = 0
    ret ^= ((input >> 5) & 1) <<3
    ret ^= ((input >> 4) & 1) <<2
    ret ^= ((input >> 3) & 1) <<1
    ret ^= ((input >> 2) & 1)
    return ret

def get_row2(input: int)->int:
    ret = 0
    for i in range(13):
        ret ^= ((input >> i) & 1) << i
    return ret

def get_row(input1: int, input2: int)->int:
    #if input1 & ((1 << 13)-1) == input2 & ((1 << 13)-1) or input2 == 0x3fff:
    #    #print("Row cut")
    #    return ((get_row1(input1))) * -1, True
    return ((get_row2(input2)) << 4) ^ ((get_row1(input1)))

def get_col(input: int)->int:
    ret = 0
    for i in range(11):
        ret ^= ((input >> i) & 1) << i
    return ret

def get_idxs(init_line, tz):
    global cmd_idx
    global time_idx
    if tz:
        print("Parse using TZ")
        if '"ASync (TZ)"' in init_line:
            cmd_idx = init_line.index('"ASync (TZ)"') 
        else:
            cmd_idx = init_line.index('"CMD (TZ)"') 
    else:
        cmd_idx = init_line.index('"CMD"') 
    time_idx = init_line.index('"Time"') 

def get_output_name(file_name, raw):
    output_name = file_name[file_name.rfind("/"):]
    output_name = output_name.replace(".csv","")
    if raw: output_name += "_RAW"
    output_name = "./output" + output_name + ".parsed.out"
    print(output_name)
    return output_name

bg_cmds = {"ACT", "WRP", "WRPA", "WR", "WRA", "RD", "RDA", "PREpb"}
bk_cmds = {"ACT", "WRP", "WRPA", "WR", "WRA", "RD", "RDA", "REFsb", "RFMsb", "PREsb", "PREpb"}
cid_cmds = {"ACT", "WRP", "WRPA", "WR", "WRA", "RD", "RDA", "REFab", "RFMab", "REFsb", "RFMsb", "PREab", "PREsb", "PREpb"}
col_cmds = {"WRP", "WRPA", "WR", "WRA", "RD", "RDA"}
two_cycle = {"ACT", "WRP", "WRPA", "MRW", "MRR", "WR", "WRA", "RD", "RDA"}

### RD, RDA, WR, WRA, ACT solve

def parse(file_name, tz, raw):
    with open(file_name, "r") as file:
        global OUTPUT_NAME
        OUTPUT_NAME = get_output_name(file_name, raw)
        with open(OUTPUT_NAME, "w") as output:
            init_line = file.readline().replace("\n","").split(',')
            global time_idx
            global cmd_idx
            get_idxs(init_line, tz)

            if raw: # Use to check 
                for line in file:
                    time_tmp, data = parse_line_raw(line)
                    if time_tmp == 'continue':
                        continue
                    #time_tmp = time_tmp.split(' ')

                    #time = float(time_tmp[0]) * 1000 if time_tmp[1] == 'us' else float(time_tmp[0])
                    #time = f"{time:.6f}"
                    #time = str(time)
                    clk = str((data >> 16) & 1)
                    cs_0 = str((data >> 13) & 1)
                    data = hex(data & 0x1FFF).strip('0x')
                    data = '0' * (5-len(data)) + data
                    data = data.upper()
                    output.write(time_tmp+ (" " * (14 - len(time_tmp))) + ": " + clk + " " + cs_0 + " " + data + "\n")
                exit()

            line_cnt = 0
            max_skip = 0
            skip_time = ''
            last_ret = ''
            last_cnt = 0
            last_time = -float('inf')

            act_bks = {}
            act_rows = {}

            rd_keys = set()
            rd_rows = {}
            rda_rows = {}

            wr_keys = set()
            wr_rows = {}
            wra_rows = {}

            global cnt_refab
            global cnt_rfmab
            global cnt_refsb
            global cnt_rfmsb
            global acts
            cnt_refab = 0
            cnt_rfmab = 0
            cnt_refsb = 0
            cnt_rfmsb = 0
            time_start = 0
            time_end = 0
            actcnt = list()
            acts = 0
            refs = list()

            def update_stat(cmd, ret, time):
                ### STATS ###
                global cnt_refab
                global cnt_rfmab
                global cnt_refsb
                global cnt_rfmsb
                global acts

                if cmd == "ACT":
                    idx = ret[:ret.find("col.")]
                    act_rows[idx] = act_rows.get(idx, 0) + 1
                idx = ret[:ret.find("row.")]
                if cmd == "ACT":
                    act_bks[idx] = act_bks.get(idx, 0) + 1
                    acts += 1
                if cmd == "WR":
                    if idx not in wr_keys: wr_keys.add(idx)
                    wr_rows[idx] = wr_rows.get(idx, 0) + 1
                if cmd == "WRA":
                    if idx not in wr_keys: wr_keys.add(idx)
                    wra_rows[idx] = wra_rows.get(idx, 0) + 1
                if cmd == "RD":
                    if idx not in rd_keys: rd_keys.add(idx)
                    rd_rows[idx] = rd_rows.get(idx, 0) + 1
                    #print(f"RD: {rd_rows}")
                if cmd == "RDA":
                    if idx not in rd_keys: rd_keys.add(idx)
                    rda_rows[idx] = rda_rows.get(idx, 0) + 1
                    #print(f"RDA: {rda_rows}")
                if cmd == "REFab":
                    cnt_refab += 1
                    actcnt.append(acts)
                    acts = 0

                    time_fl = time2int(time)
                    refs.append((cmd, time_fl, time))

                if cmd == "REFsb":
                    cnt_refsb += 1
                    actcnt.append(acts)
                    acts = 0 

                    time_fl = time2int(time)
                    refs.append((cmd, time_fl, time))
                if cmd == "RFMab":
                    cnt_rfmab += 1
                if cmd == "RFMsb":
                    cnt_rfmsb += 1
                ############

            prev_neg = False
            prev_output = ""
            prev_stat = ""

            last_clk = 1 # set clk 1 so the first line would be skipped for tz mode

            for line in file:
                cur_neg = False
                line_cnt += 1

                if tz:
                    time, data, last_clk, tmp = parse_line_tz(line, last_clk)
                else:
                    time, data, tmp = parse_line(line)

                if time == 'continue': continue
                cmd = get_cmd(data)
                if cmd != '' and VERBOSE: output.write("Got " + cmd + " " + bin(data)+ " og " + hex(tmp) + " \n")
                if cmd == '' or cmd in cmd_skip: continue

                time_float = time2int(time)

                if time_start == 0:
                    time_start = time_float 
                time_end = time_float 

                ret = ""
                append = ""

                #ret += "cid. "
                #if cmd in cid_cmds:
                #    ret += str(get_cid(data))
                #else:
                #    ret += 'x'
                ret += " bg. "
                if cmd in bg_cmds:
                    ret += str(get_bg(data))
                else:
                    ret += 'x'
                ret += " bk. " 
                if cmd in bk_cmds:
                    ret += str(get_bk(data))
                else:
                    ret += 'x'

                found_hi = True
                if cmd in two_cycle:
                    new_cnt = 0
                    #append += (str(new_cnt) + ": " + "0b{:014b}".format(data) + " " + " " * (7-len(hex(data))) + hex(data) + " " + time + "\n")
                    #append += ("{:2d}".format(new_cnt) + ": " + " " * (7-len(hex(data))) + hex(data).replace("0x","") + " " + time + "\n")
                    append += ("{:2d}".format(new_cnt) + ": " + "{:04X}".format(data) + " " + time + "\n")

                    new_data = int()
                    new_time = str()

                    if tz:
                        cnt_pos_edge = 0

                        fallback_score = 0
                        fallback_data = int()
                        fallback_time = ""
                        fallbacnt_cnt = 0
                        fallback_limit = 11
                        
                        while cnt_pos_edge < 2 and new_cnt < fallback_limit:
                            try:
                                new_line = next(file)
                                new_time, new_data, last_clk, new_tmp= parse_line_tz(new_line, last_clk)
                                if new_data != -1: 
                                    new_cnt += 1
                                    if new_cnt > 9:
                                        score = (data & new_data).bit_count()
                                        if score >= fallback_score:
                                            fallback_time, fallback_data, fallback_cnt = new_time, new_data, new_cnt
                                if new_time == 'continue': continue
                                cnt_pos_edge +=1
                            except:
                                output.write("Parse exception")
                                break
                        
                        if new_cnt == fallback_limit:
                            if VERBOSE: output.write("Fallback to " + str(fallback_cnt)  + "\n")
                            new_time, new_data = fallback_time, fallback_data
                        if (new_data >> 13) & 1 != 1:
                            output.write("ERROR! CS_0 not 1 @ " + new_time + "\n")
                           
                        
                    else:
                        for i in range(2): 

                            while True:

                             try:
                                 new_line = next(file)
                                 new_cnt += 1
                                 new_time, new_data, tmp = parse_line(new_line)
                                 if new_time != 'continue': break
                             except:
                                 break

                    #append += (str(new_cnt) + ": " + "0b{:014b}".format(new_data) + " " + " "* (7-len(hex(new_data))) + hex(new_data) + " " + new_time + "\n")
                    append += ("{:2d}".format(new_cnt) + ": " + "{:04X}".format(new_data) + " " + new_time + "\n")

                ret += " row. "
                if cmd == "ACT":
                    tmp_row = get_row(data, new_data)
                    row = str(tmp_row)
                    row += " " * (6 - len(row))
                    ret += row 
                else:
                    ret += 'x     '


                ret += " col. "
                if cmd in col_cmds:
                    ret += str(get_col(new_data))
                else:
                    ret += 'x'

                ### throw out if same instruction within 0.6 ns ###
                last_ret = ret
                last_cnt = line_cnt
                last_time = time_float


                #foo = cmd
                if cmd in col_cmds:
                    if ((new_data >> 10) & 1) == 0: 
                        cmd += "A"
                        #cmd += "A"

                update_stat(cmd, ret, time)
                ret = cmd + " " * (10 - len(cmd)) + ret

                #output.write(str(time)+ (" " * (14 - len(time))) + ": "+ str(ret) + "\n")
                output.write("{:.5f}".format(time_float / 1000)+ " us: "+ str(ret) + "\n")
                if VERBOSE: output.write(append)

                prev_neg = cur_neg

            output.write("=" * 60 + "\n")

            output.write("\nTime Tot: " + str(round(time_end - time_start, 2)) + " us start: "+ str(time_start)+ " end: "+ str(time_end) + "\n")
            #output.write(("Max skip for 2 cyc cmds: " + str(max_skip) + " @" + str(skip_time) + "\n"))
            if max_skip > 1:
                print(("ERR! Max skip for 2 cyc cmds: " + str(max_skip) + " @" + str(skip_time) + "\n"))
            
            output.write("REFab: "+ str(cnt_refab)+ " REFsb: "+ str(cnt_refsb)+ " RFMab: "+ str(cnt_rfmab)+ " RFMsb: "+ str(cnt_rfmsb) + "\n")

            time_stamp = list()
            deltas = list()
            if refs:
                last_time = 0
                for cmd, time, time_s in refs:
                    delta = '' if last_time == 0 else f"{time - last_time:.2f}"
                    time_str = f"{time:.3f}"
                    output.write(f"{cmd}:  {' ' * (12 - len(time_s))} {time_s} | {delta}\n")
                    last_time = time
            if refs:
                last_time = 0
                for cmd, time, _ in refs:
                    delta = 0.0 if last_time == 0 else time - last_time
                    #delta = 0 if last_time == 0 else {time - last_time}
                    time_str = f"{time:.3f}"
                    #output.write(f"{delta}\n")
                    deltas.append(delta)
                    time_stamp.append(time)
                    last_time = time


            sorted_bks = sorted(act_bks.items(), key=lambda kv: kv[1]) 
            output.write("\nBanks: \n")
            for bk in sorted_bks:
                output.write(str(bk[0]) + ": "+ str(bk[1]) + "\n")
            #output.write(f"Tot. {len(sorted_bks)} Banks\n\n")

            if act_rows:
                output.write("\nACT Rows: " + "\n")
                act_sum = 0
                #sorted_rws = sorted(act_rows.items(), key=lambda kv: kv[1]) 
                sorted_rws = sorted(act_rows.items(), key=lambda kv: kv[0]) 
                act_arr = []
                for rw in sorted_rws:
                    output.write(str(rw[0]) + ": "+ str(rw[1]) + "\n")
                    act_sum += rw[1]
                    act_arr.append(rw[1])
                output.write(f"Tot. {len(act_rows)} rows, {act_sum} ACTs\n")
                output.write(f"Mid. {act_arr[len(act_arr) // 2]} Min. {min(act_arr)} Max. {max(act_arr)}\n")

            if rd_keys:
                output.write("\nRows RD, RDA: " + "\n")
                #sorted_rws = sorted(rd_rows.items(), key=lambda kv: kv[1]) 
                sorted_rws = sorted(list(rd_keys))
                rd_sum = 0
                rda_sum = 0
                for rw in sorted_rws:
                    rd = rd_rows.get(rw, 0)
                    rda = rda_rows.get(rw, 0)
                    output.write(str(rw) + ": "+ str(rd) + ", " + str(rda) + "\n")
                    rd_sum += rd 
                    rda_sum += rda
                output.write(f"Tot. {(rd_sum)} RDs, {rda_sum} RDAs, {rda_sum/(rd_sum + rda_sum) * 100:.2f}% \n")

            if wr_rows or wra_rows:
                output.write("\nWR, WRA Rows: " + "\n")
                sorted_rws = sorted(list(wr_keys)) 
                for rw in sorted_rws:
                    wr = wr_rows.get(rw, 0)
                    wra = wra_rows.get(rw, 0)
                    output.write(str(rw) + ": "+ str(wr) + ", " + str(wra) + "\n")

            if actcnt:
                output.write("\nACTs/REF: " + "\n")
                for i in range(len(actcnt)):
                    cmd,_,time_s = refs[i]
                    #output.write(f"{i:4}: {actcnt[i]:5} {deltas[i]:8.2f}  {time_stamp[i]:8.2f} {cmd} \n")
                    output.write(f"{i:4}: {actcnt[i]:5} {deltas[i]:8.2f} {' ' * (14-len(time_s))}  {time_s} {cmd} \n")
                

def main(argv):
    parser = argparse.ArgumentParser(description="Parses output data from tresspass")

    parser.add_argument('-tz', '--timezoom', required=False, action='store_true', help="use time zoom")
    parser.add_argument('-r', '--raw', required=False, action='store_true', help="print raw data output")
    parser.add_argument('-v', '--verbose', required=False, action='store_true', help="verbose output")
    parser.add_argument('INPUT_FILE_LIST', nargs='+', help="Name of the file to parse")
    args = parser.parse_args()
    inputs = args.INPUT_FILE_LIST
    tz = args.timezoom
    raw = args.raw

    global VERBOSE
    VERBOSE = args.verbose

    for input in inputs:
        if VERBOSE: print("Running parcer")
        parse(input, tz, raw)
        

if __name__ == "__main__":
    main(sys.argv)