function [RF_DATA, RF_DATA_Q, HEADER, transducer_code,flag]=import_RFdata2MATLAB(DIR,filename)
%% Function which allows to import RF data and other data acquisition parameters needed for imaging 

%% IN:
% filename - *.bin binary file recorded using ArtUS device and artus_rf_test sample
% DIR - directory of the file

%% OUT:
% RF_DATA - cell format (1 x K - number of RF frames and inside N (number of RF samples) X M (number of RF rows) X P (Doppler packet)) 
% RF_DATA_Q - Q component (Hilbert transform output, source_ID 4); zeros for plain RF
% HEADER - RF data acquisition parameters: 
% HEADER{1,1}.tx_frequency - ultrasonic wave (transmission) frequency 
% HEADER{1,1}.Length_of_RF_row - number of samples in each RF row
% HEADER{1,1}.Number_of_RF_rows - number of RF scanning lines in a window
% HEADER{1,1}.Sampling_period_ns - sampling period in ns
% HEADER{1,1}.sample_size - RF data sample size in bits
% HEADER{1,1}.beam_x - start point x coordinates for each ultrasound beam in cm 
% HEADER{1,1}.beam_y - start point y coordinates for each ultrasound beam in cm
% HEADER{1,1}.angle - angle in radians (the angle is given relative to  the perpendicular to the center of the probe’s surface)
% HEADER{1,1}.time_stamps - time stamps for each RF scanline (in samples)
% HEADER{1,1}.mode - RF0005 only: 0 = BRF, 1 = BCD (colour Doppler), 2 = BPW (pulsed wave)
% HEADER{1,1}.DopplerPacketSize - RF0005 only: shots per beam (1 = no packet)
% transducer_code - type, bandwidth limits (HF...LF), width of array, code of manufacturer
% flag - indicates sucessfull file reading
%
% Changes (2026-11):
%  - RF0005: the R x P time stamps are now counted in the frame size. Before,
%    long recordings failed at the end of the file ("Index exceeds ...").
%  - Reading stops cleanly at the end of the file / at an incomplete last frame.
%  - The file is closed after reading.

RF_DATA = {}; RF_DATA_Q = {}; HEADER = {}; transducer_code = [];

fid=fopen([DIR,filename]);                                                       

if (fid~=-1)                                                               %% Error check if file is empty 
 File_size=length(fread(fid));                                             %% Estimates the size of file in bytes 
 fclose(fid);
 transducer_code=filename(21:end-4);                                       %% Char, transducer code: type, bandwidth limits (HF...LF), width of array, code of manufacturer
 flag=1;
else  
 errordlg('Selected empty file')
 flag=0;
 return;
end

fid = fopen([DIR,filename]);
cleanupFid = onCleanup(@() fclose(fid));                                   % file is always closed
A = fread(fid,6,'*char');
A_temp = A;

number_of_header_els = 7;                                   % old files: no 'RFxxxx' tag
has_tag = numel(A) == 6 && any(strcmp(A', {'RF0001','RF0002','RF0003','RF0004','RF0005'}));
if has_tag
    number_of_header_els = 11;
    if strcmp(A','RF0005')
        number_of_header_els = 13;
    end
else
    frewind(fid);                                           % no tag -> data starts at byte 0
end
tag = '';
if has_tag, tag = A_temp'; end

%% loop control variables
size_in_bytes_global = 6 * has_tag;                         % account for the 6-byte tag
stop = true;
i = 1;

%% --------------------------------------------------------------------------------------------------------------------------------------------
%% Loop for RF frames reading and reshaping and construction of header for each frame (in case of scanning parameter changes, i.e. RF window size) 

h = waitbar(0,'Loading file, please wait...');
cleanupWb = onCleanup(@() delete(h(isgraphics(h))));                       % waitbar always closed
while (stop)   
    header = struct();
    A = fread(fid,number_of_header_els,'int32');
    if numel(A) < number_of_header_els, break; end                         % end of file

    %% Reads *.bin file recorded using ArtUS device and artus_rf_test sample 
    if (number_of_header_els==13)         
        header.number_of_frames = A(1);                                    %% Number of frames in a file
        header.header_size = A(2);                                         %% RF header size in bytes
        header.frame_size = A(3);                                          %% RF frame size in bytes 
        header.mode = A(4);                                                %% RF Data mode: BRF = 0; BCD = 1; BPW = 2
        header.source_ID = A(5);                                           %% RF data source ID
        header.tx_frequency=A(6);                                          %% Transmission frequency, in Hz
        header.frame_rate=A(7)/100;                                        %% The actual number of frames per second, since streaming started 
        header.Length_of_RF_row=A(8);                                      %% Number of RF signal samples (1 symbol in data file)
        header.Number_of_RF_rows=A(9);                                     %% Number of RF signal rows in a predefined RF Window
        header.Sampling_period_ns=A(10);                                   %% Sampling_period, nanoseconds
        header.sample_size=A(11);                                          %% No of BIT's per RF sample 
        start_depth=A(12);                                                 %% Scanning start depth in mm (offset for each beam)
        header.DopplerPacketSize = A(13);                                  %% DopplerPacketSize; if = 1; its not CD mode
    elseif (number_of_header_els==11)
        header.number_of_frames = A(1);
        header.header_size = A(2);
        header.frame_size = A(3);
        header.source_ID = A(4);
        header.tx_frequency=A(5);
        header.frame_rate=A(6)/100;
        header.Length_of_RF_row=A(7);
        header.Number_of_RF_rows=A(8);
        header.Sampling_period_ns=A(9);
        header.sample_size=A(10);
        start_depth=A(11);
    else
        header.tx_frequency=A(1);
        header.frame_rate=A(2)/100;
        header.Length_of_RF_row=A(3);
        header.Number_of_RF_rows=A(4);
        header.Sampling_period_ns=A(5);
        header.sample_size=A(6);
        start_depth=A(7);
    end

    %% ErrorCheck for binary file reading mistakes
    if ((header.sample_size~=16)&&(header.sample_size~=32))
        if i == 1                                                          % nothing valid read
            errordlg('Wrong structure of the file')
            flag=0;
            RF_DATA = {}; RF_DATA_Q = {}; HEADER = {}; transducer_code=[];
            return;
        end
        break;                                                             % trailing bytes after valid frames
    end
    flag=1;

    %% Start position and orientation of each beam
    Start_point_position_and_orient=fread(fid,3*header.Number_of_RF_rows,'int32'); 
    if numel(Start_point_position_and_orient) < 3*header.Number_of_RF_rows, break; end

    %% Relative angle for each beam (0 for linear array)
    header.angle=Start_point_position_and_orient(3:3:end)./1000000;        %% angle of the beam relative to the probe normal [rad]

    %% Start position (x,y) of each beam
    header.beam_x=Start_point_position_and_orient(1:3:end)/10000+(start_depth/10*sin(header.angle));  %% Start x coordinates of each beam, cm
    header.beam_y=Start_point_position_and_orient(2:3:end)/10000+(start_depth/10*cos(header.angle));  %% Start y coordinates of each beam, cm

    header.Speed_of_sound=1540;                                            %% Speed of Sound, m/s

    %% Time stamps: R per frame (RF0003/RF0004), R x P per frame (RF0005)
    n_ts = 0;
    if any(strcmp(tag, {'RF0003','RF0004'}))
        n_ts = header.Number_of_RF_rows;
    elseif strcmp(tag, 'RF0005')
        n_ts = header.Number_of_RF_rows * max(1, header.DopplerPacketSize);
    end
    if n_ts > 0
        header.time_stamps = fread(fid, n_ts, 'uint32');
        if numel(header.time_stamps) < n_ts, break; end
    end

    %% -------------- Read RF data ---------------------------------------------------------------------
    P = 1;
    if isfield(header,'DopplerPacketSize') && header.DopplerPacketSize > 1
        P = header.DopplerPacketSize;
    end
    is_iq = isfield(header,'source_ID') && (header.source_ID == 4);

    L = header.Length_of_RF_row;
    R = header.Number_of_RF_rows;
    n_plane = L * P * R;                                  % samples in one plane (I or RF)

    if is_iq
        size_of_frame = 2 * n_plane;                      % I plane + Q plane
    else
        size_of_frame = n_plane;
    end
    frame_to_reshape = fread(fid, size_of_frame, 'int16');
    if numel(frame_to_reshape) < size_of_frame, break; end % incomplete last frame

    HEADER{i}=header;

    % file order: samples fastest, then packet, then row -> reshape [L,P,R], return [L,R,P]
    RF_DATA{i} = permute(reshape(frame_to_reshape(1:n_plane), L, P, R), [1 3 2]);
    if is_iq
        RF_DATA_Q{i} = permute(reshape(frame_to_reshape(n_plane+1:end), L, P, R), [1 3 2]);
    else
        RF_DATA_Q{i} = zeros(L, R, P);
    end

    %% bytes of this frame: header + beam positions + time stamps + RF data
    size_in_bytes_run = (number_of_header_els*4) + (3*R*4) + (n_ts*4) + (size_of_frame*2);

    size_in_bytes_global=size_in_bytes_global+size_in_bytes_run;
    if isgraphics(h), waitbar(min(1, size_in_bytes_global / File_size), h); end

    i=i+1;
    stop = (File_size-size_in_bytes_global) >= size_in_bytes_run;
    clear frame_to_reshape 
end

if isempty(RF_DATA)
    flag = 0;
end
end
